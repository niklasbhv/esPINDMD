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

#pragma once

#include "application/Clock.hpp"
#include "application/Sleep.hpp"
#include "bus/I2c.hpp"
#include "cli/Cli.hpp"
#include "controller/Action.hpp"
#include "controller/DeepSleep.hpp"
#include "display/Matrix.hpp"
#include "network/Auth.hpp"
#include "network/Certificate.hpp"
#include "network/Mqtt.hpp"
#include "network/Web.hpp"
#include "network/Wifi.hpp"
#include "rtc/Ds3231.hpp"
#include "sensor/LightSensor.hpp"
#include "storage/Configuration.hpp"
#include "storage/Sd.hpp"
#include "update/Ota.hpp"

// Time each application is shown
constexpr uint32_t SHOW_APPLICATION_MS = 5000;
// Time without further changes before the configuration gets saved
constexpr uint32_t SAVE_DELAY_MS = 5000;
// Number of indexed GIFs between two updates of the progress on the matrix
constexpr uint32_t INDEX_PROGRESS_STEP = 10;
// Time notices, e.g. a missing SD card, are shown on boot
constexpr uint32_t NOTICE_MS = 3000;
// Interval of checking the sleep schedule
constexpr uint32_t SLEEP_CHECK_INTERVAL_MS = 1000;
// Delay before restarting, so pending responses and messages get out
constexpr uint32_t RESTART_DELAY_MS = 1000;

class SystemController {
 private:
  // Hardware components
  std::unique_ptr<storage::sd::Sd> _sd;
  std::unique_ptr<network::wifi::Wifi> _wifi;
  // Optional, only set if a light sensor was found
  std::unique_ptr<sensor::light::LightSensor> _light;
  // Optional, only set if a real time clock was found
  std::unique_ptr<rtc::Ds3231> _rtc;
  // Software components
  std::unique_ptr<application::clock::Clock> _clock;
  std::unique_ptr<network::mqtt::Mqtt> _mqtt;
  std::unique_ptr<cli::Cli> _cli;
  std::unique_ptr<network::web::Web> _web;
  update::ota::Ota _ota;
  AnimatedGIF _gif;
  // Pending configuration changes
  bool _config_dirty = false;
  uint32_t _config_changed_at = 0;
  bool _restart_requested = false;
  uint32_t _restart_requested_at = 0;
  application::sleep::Schedule _sleep;
  uint32_t _sleep_checked_at = 0;

  bool displayGif(const String& filename);
  void wait(uint32_t ms);
  bool keepRendering();
  void runUpdate();
  void setupI2c();
  void createSdStructure();
  std::vector<controller::Action> createActions();
  void addClockActions(std::vector<controller::Action>& actions);
  void onSettingChanged(const storage::settings::Setting& setting);
  void printDeviceInfo();
  void fillState(JsonObject state);
  void requestRestart();
  void updateSleep();
  bool deepSleepAvailable() const;
  [[noreturn]] void enterDeepSleep();
  void setPowerManually(bool on);
  void setupMqtt();
  void setupCli();
  void setupWeb();
  void showPortalScreen();
  bool healthy();

 public:
  void begin();
  void applicationLoop();
  void systemLoop();
};
