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

#include "Mqtt.hpp"

#include <cmath>

#include "update/Version.hpp"

namespace network::mqtt {

/**
 * Constructor of the Mqtt class
 *
 * @param handlers Functions used to apply commands and retrieve states
 */
Mqtt::Mqtt(Handlers handlers)
    : _mqtt_client(_wifi_client), _handlers(std::move(handlers)) {}

/**
 * Function used to set up the client and topics, needs to be called
 * after the Wi-Fi component is initialized
 */
void Mqtt::begin() {
  // Home Assistant only allows [a-zA-Z0-9_-] in node ids
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  mac.toLowerCase();
  _node_id = std::string("espindmd_") + mac.c_str();
  _client_id = client_id.empty() ? _node_id : client_id;

  std::string base = "espindmd/" + _node_id;
  _availability_topic = base + "/availability";
  _light_state_topic = base + "/matrix/state";
  _light_command_topic = base + "/matrix/set";
  _update_state_topic = base + "/update/state";
  _update_command_topic = base + "/update/install";
  _gif_order_state_topic = base + "/gif/order/state";
  _gif_order_command_topic = base + "/gif/order/set";
  _illuminance_state_topic = base + "/light_sensor/illuminance";
  _illuminance_availability_topic = base + "/light_sensor/availability";
  _auto_brightness_state_topic = base + "/matrix/auto_brightness/state";
  _auto_brightness_command_topic = base + "/matrix/auto_brightness/set";
  _time_source_state_topic = base + "/clock/source";
  _rtc_temperature_state_topic = base + "/rtc/temperature";
  _rtc_availability_topic = base + "/rtc/availability";

  _server = server;
  _mqtt_client.setServer(_server.c_str(), port);
  _mqtt_client.setBufferSize(BUFFER_SIZE);
  _mqtt_client.setCallback(
      [this](char* topic, uint8_t* payload, size_t length) {
        onMessage(topic, payload, length);
      });

  connect();
}

/**
 * Function used to connect to the broker. On success the discovery,
 * availability and current states are published and the command topics
 * are subscribed.
 */
bool Mqtt::connect() {
  if (WiFi.status() != WL_CONNECTED) return false;

  Serial.printf("MQTT: Connecting to %s:%u...\r\n", _server.c_str(), port);
  const char* user = username.empty() ? nullptr : username.c_str();
  const char* pass = password.empty() ? nullptr : password.c_str();
  // The last will marks the device as unavailable if the connection drops
  if (!_mqtt_client.connect(_client_id.c_str(), user, pass,
                            _availability_topic.c_str(), 0, true, "offline")) {
    Serial.printf("MQTT: Connection failed, state %d\r\n",
                  _mqtt_client.state());
    return false;
  }
  Serial.println("MQTT: Connected to server!");

  publishDiscovery();
  _mqtt_client.publish(_availability_topic.c_str(), "online", true);
  _mqtt_client.subscribe(_light_command_topic.c_str());
  _mqtt_client.subscribe(_update_command_topic.c_str());
  _mqtt_client.subscribe(_gif_order_command_topic.c_str());
  if (_handlers.get_illuminance) {
    _mqtt_client.subscribe(_auto_brightness_command_topic.c_str());
  }
  publishLightState();
  publishUpdateState();
  publishGifOrderState();
  publishIlluminance(true);
  publishAutoBrightnessState();
  publishTimeSource();
  publishRtcTemperature();
  return true;
}

/**
 * Function used to keep the connection alive and process incoming
 * messages, reconnects in a non-blocking manner if the connection is lost.
 * Needs to be called frequently.
 */
void Mqtt::loop() {
  if (_mqtt_client.connected()) {
    _mqtt_client.loop();
    return;
  }
  // Without Wi-Fi there is nothing to back off from
  if (WiFi.status() != WL_CONNECTED) return;
  uint32_t now = millis();
  if (now - _last_reconnect_attempt < _reconnect_interval) return;
  _last_reconnect_attempt = now;
  if (connect()) {
    _reconnect_interval = RECONNECT_INTERVAL_MS;
  } else {
    _reconnect_interval =
        std::min(_reconnect_interval * 2, MAX_RECONNECT_INTERVAL_MS);
  }
}

/**
 * Function used to add the device information shared by all entities
 */
void Mqtt::addDevice(JsonDocument& doc) {
  JsonObject device = doc["device"].to<JsonObject>();
  device["identifiers"].add(_node_id);
  device["name"] = "esPINDMD";
  device["model"] = "esPINDMD";
  device["model_id"] = ESPINDMD_ENV;
  device["sw_version"] = ESPINDMD_VERSION;
}

/**
 * Function used to publish the Home Assistant discovery of all entities
 * see https://www.home-assistant.io/integrations/light.mqtt/#json-schema
 * https://www.home-assistant.io/integrations/update.mqtt/
 * https://www.home-assistant.io/integrations/select.mqtt/
 * https://www.home-assistant.io/integrations/sensor.mqtt/
 * and https://www.home-assistant.io/integrations/switch.mqtt/
 */
void Mqtt::publishDiscovery() {
  std::string payload;
  std::string prefix = std::string(DISCOVERY_PREFIX);

  // Matrix as light with on/off, brightness and the text colour
  JsonDocument light;
  addDevice(light);
  light["name"] = "Matrix";
  light["unique_id"] = _node_id + "_matrix";
  light["schema"] = "json";
  light["availability_topic"] = _availability_topic;
  light["command_topic"] = _light_command_topic;
  light["state_topic"] = _light_state_topic;
  light["supported_color_modes"].add("rgb");
  serializeJson(light, payload);
  // Retained, so Home Assistant picks up the device after a restart
  if (!_mqtt_client.publish(
          (prefix + "/light/" + _node_id + "/matrix/config").c_str(),
          payload.c_str(), true)) {
    Serial.println("MQTT: Failed to publish light discovery!");
  }

  // Firmware as update entity
  JsonDocument update;
  addDevice(update);
  update["name"] = "Firmware";
  update["unique_id"] = _node_id + "_firmware";
  update["device_class"] = "firmware";
  update["entity_category"] = "config";
  update["availability_topic"] = _availability_topic;
  update["state_topic"] = _update_state_topic;
  update["command_topic"] = _update_command_topic;
  update["payload_install"] = PAYLOAD_INSTALL;
  payload.clear();
  serializeJson(update, payload);
  if (!_mqtt_client.publish(
          (prefix + "/update/" + _node_id + "/firmware/config").c_str(),
          payload.c_str(), true)) {
    Serial.println("MQTT: Failed to publish update discovery!");
  }

  // Order of the GIFs as select
  JsonDocument gif_order;
  addDevice(gif_order);
  gif_order["name"] = "GIF order";
  gif_order["unique_id"] = _node_id + "_gif_order";
  gif_order["entity_category"] = "config";
  gif_order["icon"] = "mdi:shuffle-variant";
  gif_order["availability_topic"] = _availability_topic;
  gif_order["state_topic"] = _gif_order_state_topic;
  gif_order["command_topic"] = _gif_order_command_topic;
  gif_order["options"].add(GIF_ORDER_RANDOM);
  gif_order["options"].add(GIF_ORDER_SEQUENTIAL);
  payload.clear();
  serializeJson(gif_order, payload);
  if (!_mqtt_client.publish(
          (prefix + "/select/" + _node_id + "/gif_order/config").c_str(),
          payload.c_str(), true)) {
    Serial.println("MQTT: Failed to publish GIF order discovery!");
  }

  publishLightSensorDiscovery(prefix);
  publishClockDiscovery(prefix);
}

/**
 * Function used to publish the discovery of the light sensor entities. As
 * the sensor is optional, the entities are removed if it is not connected,
 * otherwise they would stay in Home Assistant after removing the sensor.
 */
void Mqtt::publishLightSensorDiscovery(const std::string& prefix) {
  std::string illuminance_topic =
      prefix + "/sensor/" + _node_id + "/illuminance/config";
  std::string auto_brightness_topic =
      prefix + "/switch/" + _node_id + "/auto_brightness/config";
  if (!_handlers.get_illuminance) {
    // An empty retained payload removes the entity
    _mqtt_client.publish(illuminance_topic.c_str(), "", true);
    _mqtt_client.publish(auto_brightness_topic.c_str(), "", true);
    return;
  }

  // Illuminance as sensor, unavailable while the sensor is not responding
  JsonDocument illuminance;
  addDevice(illuminance);
  illuminance["name"] = "Illuminance";
  illuminance["unique_id"] = _node_id + "_illuminance";
  illuminance["device_class"] = "illuminance";
  illuminance["state_class"] = "measurement";
  illuminance["unit_of_measurement"] = "lx";
  illuminance["suggested_display_precision"] = 0;
  illuminance["availability_mode"] = "all";
  illuminance["availability"][0]["topic"] = _availability_topic;
  illuminance["availability"][1]["topic"] = _illuminance_availability_topic;
  illuminance["state_topic"] = _illuminance_state_topic;
  std::string payload;
  serializeJson(illuminance, payload);
  if (!_mqtt_client.publish(illuminance_topic.c_str(), payload.c_str(), true)) {
    Serial.println("MQTT: Failed to publish illuminance discovery!");
  }

  // Automatic brightness as switch
  JsonDocument auto_brightness;
  addDevice(auto_brightness);
  auto_brightness["name"] = "Auto brightness";
  auto_brightness["unique_id"] = _node_id + "_auto_brightness";
  auto_brightness["entity_category"] = "config";
  auto_brightness["icon"] = "mdi:brightness-auto";
  auto_brightness["availability_topic"] = _availability_topic;
  auto_brightness["state_topic"] = _auto_brightness_state_topic;
  auto_brightness["command_topic"] = _auto_brightness_command_topic;
  payload.clear();
  serializeJson(auto_brightness, payload);
  if (!_mqtt_client.publish(auto_brightness_topic.c_str(), payload.c_str(),
                            true)) {
    Serial.println("MQTT: Failed to publish auto brightness discovery!");
  }
}

/**
 * Function used to publish the discovery of the clock entities, the
 * temperature of the RTC is removed if no RTC is connected
 */
void Mqtt::publishClockDiscovery(const std::string& prefix) {
  // Source of the time as enum sensor
  JsonDocument time_source;
  addDevice(time_source);
  time_source["name"] = "Time source";
  time_source["unique_id"] = _node_id + "_time_source";
  time_source["device_class"] = "enum";
  time_source["entity_category"] = "diagnostic";
  time_source["icon"] = "mdi:clock-check-outline";
  for (const char* option : TIME_SOURCES) time_source["options"].add(option);
  time_source["availability_topic"] = _availability_topic;
  time_source["state_topic"] = _time_source_state_topic;
  std::string payload;
  serializeJson(time_source, payload);
  if (!_mqtt_client.publish(
          (prefix + "/sensor/" + _node_id + "/time_source/config").c_str(),
          payload.c_str(), true)) {
    Serial.println("MQTT: Failed to publish time source discovery!");
  }

  std::string temperature_topic =
      prefix + "/sensor/" + _node_id + "/rtc_temperature/config";
  if (!_handlers.get_rtc_temperature) {
    // An empty retained payload removes the entity
    _mqtt_client.publish(temperature_topic.c_str(), "", true);
    return;
  }

  // Temperature of the RTC, unavailable while it is not responding
  JsonDocument temperature;
  addDevice(temperature);
  temperature["name"] = "RTC temperature";
  temperature["unique_id"] = _node_id + "_rtc_temperature";
  temperature["device_class"] = "temperature";
  temperature["state_class"] = "measurement";
  temperature["unit_of_measurement"] = "\u00b0C";
  temperature["suggested_display_precision"] = 1;
  temperature["entity_category"] = "diagnostic";
  temperature["availability_mode"] = "all";
  temperature["availability"][0]["topic"] = _availability_topic;
  temperature["availability"][1]["topic"] = _rtc_availability_topic;
  temperature["state_topic"] = _rtc_temperature_state_topic;
  payload.clear();
  serializeJson(temperature, payload);
  if (!_mqtt_client.publish(temperature_topic.c_str(), payload.c_str(), true)) {
    Serial.println("MQTT: Failed to publish RTC temperature discovery!");
  }
}

/**
 * Function used to publish the current state of the matrix
 */
void Mqtt::publishLightState() {
  if (!_mqtt_client.connected()) return;

  LightState state = _handlers.get_light_state();
  JsonDocument doc;
  doc["state"] = state.on ? "ON" : "OFF";
  doc["brightness"] = state.brightness;
  doc["color_mode"] = "rgb";
  JsonObject colour = doc["color"].to<JsonObject>();
  colour["r"] = state.colour.r;
  colour["g"] = state.colour.g;
  colour["b"] = state.colour.b;

  std::string payload;
  serializeJson(doc, payload);
  _mqtt_client.publish(_light_state_topic.c_str(), payload.c_str(), true);
}

/**
 * Function used to publish the current state of the firmware update
 */
void Mqtt::publishUpdateState() {
  if (!_mqtt_client.connected()) return;

  UpdateState state = _handlers.get_update_state();
  JsonDocument doc;
  doc["installed_version"] = state.installed_version;
  doc["latest_version"] = state.latest_version;
  if (!state.release_url.empty()) doc["release_url"] = state.release_url;
  if (!state.release_summary.empty()) {
    doc["release_summary"] = state.release_summary;
  }
  doc["in_progress"] = state.in_progress;
  if (state.percentage >= 0) {
    doc["update_percentage"] = state.percentage;
  } else {
    doc["update_percentage"] = nullptr;
  }

  std::string payload;
  serializeJson(doc, payload);
  _mqtt_client.publish(_update_state_topic.c_str(), payload.c_str(), true);
}

/**
 * Function used to publish the current order of the GIFs
 */
void Mqtt::publishGifOrderState() {
  if (!_mqtt_client.connected()) return;
  const char* state =
      _handlers.get_gif_random() ? GIF_ORDER_RANDOM : GIF_ORDER_SEQUENTIAL;
  _mqtt_client.publish(_gif_order_state_topic.c_str(), state, true);
}

/**
 * Function used to publish the illuminance of the light sensor. Changes are
 * throttled, as the sensor is read every second.
 *
 * @param force Publish even if the illuminance barely changed
 */
void Mqtt::publishIlluminance(bool force) {
  if (!_mqtt_client.connected() || !_handlers.get_illuminance) return;

  float lux = _handlers.get_illuminance();
  bool available = lux >= 0;
  bool was_available = _published_lux >= 0;
  uint32_t elapsed = millis() - _published_lux_at;
  if (!force && _published_lux_once && available == was_available) {
    if (!available) return;
    float threshold = std::max(1.0f, _published_lux * ILLUMINANCE_CHANGE);
    bool changed = std::fabs(lux - _published_lux) >= threshold;
    if (elapsed < ILLUMINANCE_MIN_INTERVAL_MS) return;
    if (!changed && elapsed < ILLUMINANCE_MAX_INTERVAL_MS) return;
  }

  if (available) {
    char value[16];
    snprintf(value, sizeof(value), "%.1f", lux);
    _mqtt_client.publish(_illuminance_state_topic.c_str(), value, true);
  }
  _mqtt_client.publish(_illuminance_availability_topic.c_str(),
                       available ? "online" : "offline", true);
  _published_lux = available ? lux : -1;
  _published_lux_at = millis();
  _published_lux_once = true;
}

/**
 * Function used to publish whether the automatic brightness is enabled
 */
void Mqtt::publishAutoBrightnessState() {
  if (!_mqtt_client.connected() || !_handlers.get_auto_brightness) return;
  _mqtt_client.publish(_auto_brightness_state_topic.c_str(),
                       _handlers.get_auto_brightness() ? "ON" : "OFF", true);
}

/**
 * Function used to publish the source of the current time
 */
void Mqtt::publishTimeSource() {
  if (!_mqtt_client.connected() || !_handlers.get_time_source) return;
  _mqtt_client.publish(_time_source_state_topic.c_str(),
                       _handlers.get_time_source(), true);
}

/**
 * Function used to publish the temperature of the RTC, it only changes
 * about once a minute, so no throttling is needed
 */
void Mqtt::publishRtcTemperature() {
  if (!_mqtt_client.connected() || !_handlers.get_rtc_temperature) return;
  float temperature = _handlers.get_rtc_temperature();
  bool available = !std::isnan(temperature);
  if (available) {
    char value[16];
    snprintf(value, sizeof(value), "%.2f", temperature);
    _mqtt_client.publish(_rtc_temperature_state_topic.c_str(), value, true);
  }
  _mqtt_client.publish(_rtc_availability_topic.c_str(),
                       available ? "online" : "offline", true);
}

/**
 * Callback invoked whenever a message gets published to a subscribed topic
 */
void Mqtt::onMessage(char* topic, uint8_t* payload, size_t length) {
  if (_light_command_topic == topic) {
    onLightCommand(payload, length);
  } else if (_update_command_topic == topic) {
    if (length == strlen(PAYLOAD_INSTALL) &&
        memcmp(payload, PAYLOAD_INSTALL, length) == 0) {
      _handlers.on_install();
    }
  } else if (_gif_order_command_topic == topic) {
    std::string option(reinterpret_cast<char*>(payload), length);
    if (option == GIF_ORDER_RANDOM || option == GIF_ORDER_SEQUENTIAL) {
      _handlers.on_gif_order(option == GIF_ORDER_RANDOM);
    } else {
      Serial.printf("MQTT: Invalid GIF order: %s\r\n", option.c_str());
    }
    // Confirm the state, this also resets an invalid selection
    publishGifOrderState();
  } else if (_auto_brightness_command_topic == topic &&
             _handlers.on_auto_brightness) {
    std::string state(reinterpret_cast<char*>(payload), length);
    if (state == "ON" || state == "OFF") {
      _handlers.on_auto_brightness(state == "ON");
    }
    publishAutoBrightnessState();
  }
}

/**
 * Function used to handle light commands.
 * Expects payloads like
 * {"state": "ON", "brightness": 128, "color": {"r": 255, "g": 0, "b": 0}}
 */
void Mqtt::onLightCommand(uint8_t* payload, size_t length) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, length);
  if (err) {
    Serial.printf("MQTT: Invalid command: %s\r\n", err.c_str());
    return;
  }

  LightCommand command;
  if (doc["state"].is<const char*>()) {
    command.on = strcmp(doc["state"].as<const char*>(), "ON") == 0;
  }
  if (doc["brightness"].is<uint8_t>()) {
    command.brightness = doc["brightness"].as<uint8_t>();
  }
  JsonObject colour = doc["color"];
  if (colour["r"].is<uint8_t>() && colour["g"].is<uint8_t>() &&
      colour["b"].is<uint8_t>()) {
    command.colour =
        Colour{colour["r"].as<uint8_t>(), colour["g"].as<uint8_t>(),
               colour["b"].as<uint8_t>()};
  }
  _handlers.on_light_command(command);
  // Confirm the new state, Home Assistant waits for it
  publishLightState();
}

/**
 * Function used to check if the client is connected to the broker
 */
bool Mqtt::connected() { return _mqtt_client.connected(); }

}  // namespace network::mqtt
