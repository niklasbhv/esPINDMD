/**
 *  Copyright 2025 Niklas Meyer
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 */

#include "SystemController.hpp"

/**
 * Function used to initialize the SystemController
 */
void SystemController::begin() {
  // The configuration is loaded from the internal flash first, as it
  // contains the pins of the SD card and the matrix
  storage::configuration::Configuration::load();

  Serial.println("SystemController: Initializing the hardware components...");
  // A config.json on the SD card overrides the stored configuration
  _sd = std::make_unique<storage::sd::Sd>();
  if (_sd->begin()) {
    storage::configuration::Configuration::importFromSd();
    // The imported file may contain the pins that just failed, store the
    // working ones instead so the configuration fixes itself
    if (_sd->restoreWorkingPins()) {
      storage::configuration::Configuration::save();
    }
  }
  delay(2000);
  // setup the matrix configuration
  display::matrix::Matrix::begin();
  display::matrix::Matrix::printLogo();
  setupI2c();
  // Index the GIFs if they changed, showing the number of indexed GIFs on
  // the matrix
  if (_sd->available()) {
    display::matrix::Matrix::printLines({"Checking GIFs"});
    _sd->indexGifs([](uint32_t count) {
      if (count % INDEX_PROGRESS_STEP != 0) return;
      display::matrix::Matrix::printLines({"Indexing GIFs", String(count)});
    });
    display::matrix::Matrix::printLines(
        {"Indexed GIFs", String(_sd->gifCount())});
    delay(NOTICE_MS);
    display::matrix::Matrix::printLogo();
  }
  // setup the Wi-Fi configuration, the setup portal runs in the background
  network::wifi::PortalCallbacks callbacks;
  callbacks.on_open = [this]() {
    // Show how to reach the setup portal while it is open
    display::matrix::Matrix::printLines(
        {"Wi-Fi Setup", String("SSID: ") + _wifi->apSsid().c_str(),
         String("Pass: ") + _wifi->apPassword().c_str(),
         WiFi.softAPIP().toString()});
  };
  callbacks.on_close = [](bool connected) {
    // Keep the credentials entered in the portal
    if (connected) storage::configuration::Configuration::save();
    display::matrix::Matrix::clearScreen();
  };
  _wifi = std::make_unique<network::wifi::Wifi>(std::move(callbacks));
  _wifi->begin();
  Serial.println("SystemController: Initialized the hardware components!");
  Serial.println("SystemController: Initializing the software components...");
  // setup the clock, restores the time from the RTC if available
  _clock = std::make_unique<application::clock::Clock>();
  _clock->begin(_rtc.get());
  _ota.begin();
  // setup MQTT if enabled
  if (network::mqtt::enable) setupMqtt();
  // setup the gif library
  _gif.begin(LITTLE_ENDIAN_PIXELS);
  // setup the configuration menu
  setupCli();
  Serial.println("SystemController: Initialized the software components!");
  delay(2000);

  // The setup screen of the Wi-Fi portal takes precedence
  if (!_sd->available() && !_wifi->portalActive()) {
    display::matrix::Matrix::printLines({"No SD card", "Clock only"});
    delay(NOTICE_MS);
  }
}

/**
 * Function used to look for the optional devices on the I2C bus of the
 * STEMMA QT / Qwiic port. The bus is only started if its pins do not
 * collide with the matrix or the SD card, as starting it on them would
 * break these. Without any device found, the pins are released again.
 */
void SystemController::setupI2c() {
  if (!sensor::light::enable && !rtc::enable) return;
  namespace matrix = display::matrix;
  namespace sd = storage::sd;
  namespace i2c = bus::i2c;
  const int16_t used[] = {matrix::pins_r1, matrix::pins_g1,  matrix::pins_b1,
                          matrix::pins_r2, matrix::pins_g2,  matrix::pins_b2,
                          matrix::pins_a,  matrix::pins_b,   matrix::pins_c,
                          matrix::pins_d,  matrix::pins_e,   matrix::pins_lat,
                          matrix::pins_oe, matrix::pins_clk, sd::pins_miso,
                          sd::pins_mosi,   sd::pins_clk,     sd::pins_cs};
  for (int16_t pin : used) {
    if (pin >= 0 && (pin == i2c::pins_sda || pin == i2c::pins_scl)) {
      Serial.printf(
          "SystemController: I2C pin %d is already in use, continuing "
          "without the light sensor and the RTC\r\n",
          pin);
      return;
    }
  }
  if (!i2c::I2c::begin()) return;

  if (sensor::light::enable) {
    _light = std::make_unique<sensor::light::LightSensor>();
    if (!_light->begin()) _light.reset();
  }
  if (rtc::enable) {
    _rtc = std::make_unique<rtc::Ds3231>();
    if (!_rtc->begin()) _rtc.reset();
  }
  if (!_light && !_rtc) i2c::I2c::end();
}

/**
 * Function used to set up MQTT and connect it to the matrix and the updater
 */
void SystemController::setupMqtt() {
  network::mqtt::Handlers handlers;
  handlers.on_light_command =
      [this](const network::mqtt::LightCommand& command) {
        if (command.brightness &&
            *command.brightness != display::matrix::brightness) {
          display::matrix::Matrix::setBrightness(*command.brightness);
          // Saving is deferred to bundle changes, e.g. from a slider
          _config_changed_at = millis();
          _config_dirty = true;
        }
        if (command.colour) {
          // Used for all text, shown from the next redraw on
          application::clock::colour_r = command.colour->r;
          application::clock::colour_g = command.colour->g;
          application::clock::colour_b = command.colour->b;
          _config_changed_at = millis();
          _config_dirty = true;
        }
        if (command.on) {
          display::matrix::Matrix::setPower(*command.on);
        }
      };
  handlers.get_light_state = []() {
    return network::mqtt::LightState{
        display::matrix::Matrix::isOn(), display::matrix::brightness,
        network::mqtt::Colour{application::clock::colour_r,
                              application::clock::colour_g,
                              application::clock::colour_b}};
  };
  handlers.on_install = [this]() { _ota.requestInstall(); };
  handlers.on_gif_order = [this](bool random) {
    if (random == storage::sd::play_random) return;
    storage::sd::play_random = random;
    _config_changed_at = millis();
    _config_dirty = true;
  };
  handlers.get_gif_random = []() { return storage::sd::play_random; };
  // The light sensor entities are only exposed if a sensor is connected
  if (_light) {
    handlers.get_illuminance = [this]() {
      return _light->responding() ? _light->lux() : -1.0f;
    };
    handlers.on_auto_brightness = [this](bool enable) {
      if (enable == display::matrix::dimming_enable) return;
      display::matrix::dimming_enable = enable;
      // Applies the brightness with or without dimming
      display::matrix::Matrix::setBrightness(display::matrix::brightness);
      _config_changed_at = millis();
      _config_dirty = true;
    };
    handlers.get_auto_brightness = []() {
      return display::matrix::dimming_enable;
    };
  }
  handlers.get_time_source = [this]() {
    return application::clock::Clock::sourceName(_clock->source());
  };
  // The temperature of the RTC is only exposed if a RTC is connected
  if (_rtc) {
    handlers.get_rtc_temperature = [this]() { return _rtc->temperature(); };
  }
  handlers.get_update_state = [this]() {
    const update::ota::Release& latest = _ota.latest();
    network::mqtt::UpdateState state;
    state.installed_version = update::ota::Ota::installedVersion();
    // Until a release is known the installed version is the latest one
    state.latest_version =
        _ota.checked() ? latest.version : state.installed_version;
    state.release_url = latest.release_url;
    state.release_summary = latest.release_summary;
    state.in_progress = _ota.installing();
    state.percentage = _ota.progress();
    return state;
  };
  _mqtt = std::make_unique<network::mqtt::Mqtt>(std::move(handlers));
  _mqtt->begin();
}

/**
 * Function used to set up the configuration menu and its actions
 */
void SystemController::setupCli() {
  std::vector<cli::Action> actions;
  actions.push_back(
      {"network/wifi/reset",
       "Forget the Wi-Fi credentials and reboot into the setup portal",
       [this]() {
         _wifi->reset();
         storage::configuration::Configuration::save();
         ESP.restart();
       },
       true});
  actions.push_back({"update/check", "Check for a new firmware",
                     [this]() {
                       if (!_ota.check()) {
                         Serial.println("Checking for a new firmware failed");
                       } else if (_ota.updateAvailable()) {
                         Serial.printf("Firmware %s is available\r\n",
                                       _ota.latest().version.c_str());
                       } else {
                         Serial.println("The firmware is up to date");
                       }
                       if (_mqtt) _mqtt->publishUpdateState();
                     },
                     false});
  actions.push_back({"update/install", "Install the latest firmware",
                     [this]() {
                       if (_ota.updateAvailable()) {
                         _ota.requestInstall();
                       } else {
                         Serial.println(
                             "No update available, run check "
                             "first");
                       }
                     },
                     true});
  addClockActions(actions);

  _cli = std::make_unique<cli::Cli>(
      [this](const storage::settings::Setting& setting) {
        // Apply settings that take effect immediately
        auto* value = std::get_if<uint8_t*>(&setting.value);
        if (value && *value == &display::matrix::brightness) {
          display::matrix::Matrix::setBrightness(display::matrix::brightness);
          if (_mqtt) _mqtt->publishLightState();
        }
        if (value && *value == &display::matrix::dimming_min) {
          display::matrix::Matrix::setBrightness(display::matrix::brightness);
        }
        // Keep Home Assistant in sync with the text colour
        if (value && (*value == &application::clock::colour_r ||
                      *value == &application::clock::colour_g ||
                      *value == &application::clock::colour_b)) {
          if (_mqtt) _mqtt->publishLightState();
        }
        auto* flag = std::get_if<bool*>(&setting.value);
        if (flag && *flag == &storage::sd::play_random) {
          if (_mqtt) _mqtt->publishGifOrderState();
        }
        if (flag && *flag == &display::matrix::dimming_enable) {
          display::matrix::Matrix::setBrightness(display::matrix::brightness);
          if (_mqtt) _mqtt->publishAutoBrightnessState();
        }
        auto* text = std::get_if<std::string*>(&setting.value);
        if (text && *text == &application::clock::ntp_timezone) {
          application::clock::Clock::applyTimezone();
        }
      },
      std::move(actions), [this]() { printClockInfo(); });
  _cli->begin();
}

/**
 * Function used to add the menu actions for setting and syncing the time
 */
void SystemController::addClockActions(std::vector<cli::Action>& actions) {
  cli::Action set;
  set.path = "application/clock/set";
  set.description = "Set the local date and time";
  set.confirm = false;
  set.input_hint = "2026-11-20 14:30, 14:30 or @1795000000 (UTC)";
  set.run_with_input = [this](const std::string& input) {
    time_t utc;
    std::string error;
    if (!application::clock::Clock::parse(input, utc, error)) {
      Serial.printf("Invalid time: %s\r\n", error.c_str());
      return;
    }
    bool stored = _clock->set(utc);
    Serial.printf("Time set to %s\r\n",
                  _clock->format("%Y-%m-%d %H:%M:%S %Z").c_str());
    if (stored) {
      Serial.println("Stored in the RTC, kept across reboots");
    } else if (_rtc) {
      Serial.println("Failed to store the time in the RTC");
    } else {
      Serial.println("No RTC connected, the time is lost on power loss");
    }
    if (application::clock::ntp_enable) {
      Serial.println("Note: NTP is enabled and overrides it on the next sync");
    }
  };
  actions.push_back(std::move(set));

  actions.push_back({"application/clock/sync",
                     "Sync the time with the NTP server now",
                     [this]() {
                       if (!_clock->syncNow()) {
                         Serial.println(
                             "NTP is disabled, enable "
                             "application/clock/ntp/enable first");
                       } else if (WiFi.status() != WL_CONNECTED) {
                         Serial.println(
                             "Not connected to Wi-Fi, syncing as soon as "
                             "it is connected");
                       } else {
                         Serial.println(
                             "Requested a sync, check the time using the "
                             "info (i)");
                       }
                     },
                     false});
}

/**
 * Function used to add the state of the clock and the I2C devices to the
 * info screen of the menu
 */
void SystemController::printClockInfo() {
  namespace clock = application::clock;
  if (_clock && _clock->synced()) {
    Serial.printf("Time:      %s (%s)\r\n",
                  _clock->format("%Y-%m-%d %H:%M:%S %Z").c_str(),
                  clock::Clock::sourceName(_clock->source()));
  } else {
    Serial.println("Time:      Unknown");
  }
  if (!_rtc) {
    Serial.println("RTC:       Not connected");
  } else if (!_rtc->responding()) {
    Serial.println("RTC:       Not responding");
  } else {
    float temperature = _rtc->temperature();
    Serial.printf("RTC:       DS3231, %s, %.2f C\r\n",
                  _rtc->valid() ? "time valid" : "time lost", temperature);
  }
  if (!_light) {
    Serial.println("Light:     Not connected");
  } else if (!_light->responding()) {
    Serial.println("Light:     Not responding");
  } else {
    Serial.printf("Light:     %.1f lx\r\n", _light->lux());
  }
}

/**
 * Function used for loading and displaying the given GIF file
 */
bool SystemController::displayGif(const String& filename) {
  if (!_gif.open(filename.c_str(), storage::sd::Sd::openGifFile,
                 storage::sd::Sd::closeGifFile, storage::sd::Sd::readGifFile,
                 storage::sd::Sd::seekGifFile,
                 display::matrix::Matrix::drawGif)) {
    Serial.println("SystemController: Failed to read GIF!");
    return false;
  } else {
    display::matrix::Matrix::clearScreen();
    // Keep the system parts running between frames and stop playback
    // as soon as the matrix gets turned off or an update is requested
    while (keepRendering() && _gif.playFrame(true, NULL)) {
      systemLoop();
    }
    _gif.close();
  }
  return true;
}

/**
 * Function used to wait while keeping the system parts running,
 * returns early if the rendering should stop
 */
void SystemController::wait(uint32_t ms) {
  uint32_t start = millis();
  while (millis() - start < ms && keepRendering()) {
    systemLoop();
    delay(10);
  }
}

/**
 * Function used to check if the applications should keep rendering,
 * they stop if the matrix is turned off, an update is requested or the
 * Wi-Fi setup portal is open
 */
bool SystemController::keepRendering() {
  // The setup screen of the Wi-Fi portal stays visible while it is open
  return display::matrix::Matrix::isOn() && !_ota.installRequested() &&
         !_wifi->portalActive();
}

/**
 * Function used for running the application parts of the device
 */
void SystemController::applicationLoop() {
  // Installed here instead of the system loop, as that one also runs
  // nested inside the applications
  if (_ota.installRequested()) {
    runUpdate();
    return;
  }
  if (!keepRendering()) {
    // Avoid spinning while nothing is rendered, e.g. with the matrix off
    delay(10);
    return;
  }

  // Until the time is synced, e.g. without network, no date is shown
  bool synced = _clock->synced();
  display::matrix::Matrix::printClock(synced ? _clock->format("%H:%M")
                                             : String("--:--"));
  wait(SHOW_APPLICATION_MS);
  if (!keepRendering()) return;
  if (synced) {
    display::matrix::Matrix::printDate(_clock->format("%d.%b.%Y"));
    wait(SHOW_APPLICATION_MS);
  }
  // GIFs are only available with a SD card
  if (!keepRendering() || !_sd->available() || _sd->gifCount() == 0) return;
  String filename;
  if (!_sd->next(filename)) {
    // Only happens in order, start over with the first GIF
    _sd->resetIterator();
  } else {
    displayGif(filename);
  }
}

/**
 * Function used for running the system parts of the device
 */
void SystemController::systemLoop() {
  if (_cli) _cli->loop();
  if (_wifi) _wifi->loop();
  if (_mqtt) _mqtt->loop();
  if (_light && _light->loop()) {
    display::matrix::Matrix::setAmbientLevel(_light->level());
    if (_mqtt) _mqtt->publishIlluminance();
  }
  if (_rtc && _rtc->loop() && _mqtt) _mqtt->publishRtcTemperature();
  if (_clock && _clock->loop() && _mqtt) _mqtt->publishTimeSource();

  if (_config_dirty && millis() - _config_changed_at >= SAVE_DELAY_MS) {
    _config_dirty = false;
    storage::configuration::Configuration::save();
  }

  // A new firmware is confirmed once it reached the network,
  // otherwise it gets rolled back after a timeout
  if (update::ota::Ota::pendingConfirm() && healthy()) {
    update::ota::Ota::confirm();
  }
  if (_ota.loop() && _mqtt) _mqtt->publishUpdateState();
}

/**
 * Function used to check if the device is fully operational
 */
bool SystemController::healthy() {
  if (WiFi.status() != WL_CONNECTED) return false;
  return !_mqtt || _mqtt->connected();
}

/**
 * Function used to install a requested update, runs from the main loop
 * after the applications stopped rendering. Restarts on success.
 */
void SystemController::runUpdate() {
  // Write pending configuration changes, they would be lost on restart
  if (_config_dirty) {
    _config_dirty = false;
    storage::configuration::Configuration::save();
  }

  int8_t last_published = -1;
  display::matrix::Matrix::printUpdateProgress(0);
  if (_mqtt) _mqtt->publishUpdateState();

  bool ok = _ota.install([this, &last_published](uint8_t percent) {
    display::matrix::Matrix::printUpdateProgress(percent);
    // Throttle the MQTT updates, publishing also keeps the connection alive
    if (_mqtt && percent - last_published >= 5) {
      last_published = percent;
      _mqtt->publishUpdateState();
    }
  });

  if (ok) {
    Serial.println("SystemController: Restarting into the new firmware...");
    delay(500);
    ESP.restart();
  }
  // Report the failed installation and resume the applications
  if (_mqtt) _mqtt->publishUpdateState();
  display::matrix::Matrix::clearScreen();
}
