<p align="center">
    <picture>
        <source media="(prefers-color-scheme: dark)" srcset="assets/logo/logo-dark.png">
        <source media="(prefers-color-scheme: light)" srcset="assets/logo/logo-light.png">
        <img alt="esPINDMD" src="assets/logo/logo-light.png">
    </picture>
</p>

esPINDMD is a clock and GIF player combination for playing Pinball animations.

## Features

esPINDMD supports the following features:

- Support for dual core ESP32 and ESP32-S3 based boards with PSRAM
- Easy to assemble and setup
- Random or sequential GIF playback
- Wi-Fi support including support for a fully local setup
- Support for MQTT including Home Assistant auto discovery
- Support for over the air updates compatible with Home Assistant
- Optional automatic dimming using a BH1750 light sensor
- Optional DS3231 real time clock, keeping the time without network

## Setup the development environment

The project is a regular [PlatformIO](https://platformio.org/) project. On Nix, `nix-shell` provides PlatformIO along with all other tools used by this project.

```
pio run -e adafruit_metro_esp32s3                 # build the firmware
pio run -e adafruit_metro_esp32s3 -t upload       # build and flash the firmware
pio device monitor                                # open the serial console
```

The available environments are `esp32dev`, `esp32-s3-devkitm-1` and `adafruit_metro_esp32s3`. `esp32dev` and `esp32-s3-devkitm-1` are generic environments for other ESP32 and ESP32-S3 boards meeting the [minimum requirements](#minimum-requirements). The code is formatted using `make format`.

## Setup the esPINDMD

The esPINDMD can be set up in two ways, which can also be combined:

- **Wi-Fi setup portal**: Without a configured network, the esPINDMD opens the Wi-Fi network `esPINDMD-xxxxxx` for 180 seconds, where `xxxxxx` is the end of its MAC address. The password is generated randomly on every boot and shown on the matrix as well as on the serial console. Connect to it and open `http://192.168.4.1` to select a network.
- **Serial console**: The menu described below is available a few seconds after powering on, also while the setup portal is open. This includes the Wi-Fi credentials (`network/wifi`) as well as the pins of the matrix and the SD card.

GIFs are played from the `gif` directory of the SD card, including all sub directories. The directory is created on boot if it is missing. The esPINDMD keeps an index of all GIFs (`.gifindex` in the root of the SD card), which is rebuilt on boot whenever the `gif` directory changed and is used to play them in random order. Setting `application/gif/random` to `off` plays them in the order of the index instead, with MQTT enabled this can also be changed using the `GIF order` select in Home Assistant. Without a SD card, the esPINDMD runs as a clock only.

## Sleep schedule

The matrix can be turned off at night. With `application/sleep/enable` set to `on`, it turns off at `application/sleep/start` and on again at `application/sleep/end`, both local time as `HH:MM`. The time frame may span midnight, e.g. from `17:00` to `08:00`.

Only the matrix sleeps, the esPINDMD stays connected to the network. It can still be controlled using MQTT and the web interface, the light in Home Assistant shows the matrix as off while sleeping. Turning the matrix on during the time frame keeps it on until the next time frame starts, and a matrix that was already turned off before the time frame stays off afterwards. The schedule is inactive until the time is known, e.g. after the first NTP sync or from the real time clock.

The matrix is always on after powering on or rebooting, also within the time frame. The schedule takes over again when the next time frame starts, so power cycling always brings the device back.

With MQTT enabled, the schedule shows up in Home Assistant as the `Sleep schedule` switch and the `Sleep start` and `Sleep end` text entities.

### Deep sleep

Setting `application/sleep/deep` to `on` puts the whole esPINDMD into deep sleep during the time frame instead of only turning the matrix off. **While sleeping, the device is unreachable**: the web interface, MQTT and Home Assistant can't reach or control it, Home Assistant shows it as unavailable. The web interface asks for confirmation before enabling it. To wake the device up early, disconnect and reconnect its power, it then stays awake until the next time frame starts, like after any other boot.

Deep sleep needs a DS3231 real time clock. Without one, the option can't be enabled in the web interface, and a deep sleep enabled in the configuration file or the menu only turns the matrix off, the log says so. The timer of the deep sleep runs on an inaccurate internal oscillator, so the esPINDMD wakes up a little early, checks the time using the RTC without turning the matrix on and sleeps again for the rest of the time frame. Before sleeping, `Deep sleep until HH:MM` is shown on the matrix for a moment, and the output of the matrix is held off while sleeping. Whether the panel itself still draws power depends on its power supply, deep sleep only turns off the ESP32 and the LEDs.

The deep sleep option is not exposed to Home Assistant, so the device can't be put out of reach without the warning.

## MQTT over TLS

MQTT connects unencrypted by default. Setting `network/mqtt/tls` to `on` connects using TLS (MQTTS) instead, brokers usually expect it on port `8883` (`network/mqtt/port`). With TLS enabled, the device never falls back to an unencrypted connection. If the certificates can't be used, it doesn't connect at all and the log and the web interface show the error.

The broker is always verified. On boot, the esPINDMD creates the directories `certs` and `certs/mqtt` on the SD card, each with a `README.txt` describing its files, all in PEM format:

| File | Purpose |
|---|---|
| `certs/ca.crt` | Optional. Own CA of the device, e.g. of a self-hosted broker. It is trusted in addition to the public CAs built into the firmware and also used to verify the update server. |
| `certs/mqtt/ca.crt` | Optional. CA that issued the certificate of the broker. If present, only this CA is trusted for MQTT. |
| `certs/mqtt/client.crt` + `certs/mqtt/client.key` | Optional, only together. Certificate and unencrypted private key the device authenticates itself with at the broker (mutual TLS), instead of or in addition to the username and password. |
| `certs/mqtt/client.key.enc` | Created by the device, see below. |

The private key doesn't stay unencrypted on the card. On boot, the esPINDMD encrypts `client.key` using AES-256-GCM with a random key that is generated on the device and only kept in its internal flash. It saves the result as `client.key.enc`, checks that it can decrypt it, and only then overwrites `client.key` with zeros and deletes it. From then on, the card alone does not reveal the key, and the encrypted file only works on this device. Keep a copy of the key elsewhere, e.g. to set up another device.

- To replace the key, place the new `client.key` next to the old `client.key.enc`. An unencrypted key always takes precedence and replaces the encrypted one.
- If the device can't decrypt `client.key.enc`, e.g. after erasing its flash or when the card comes from another device, MQTT does not connect and the log asks for the unencrypted key again.
- Someone who reads out the internal flash of the device in addition to the card can still decrypt the key, as the flash itself is not encrypted. The card may also keep old copies of the deleted file in blocks it remapped for wear leveling. To be safe, put the unencrypted key on a new or fully erased card.

The certificate of the broker has to contain the hostname or IP address set in `network/mqtt/server`. The files are read on boot, so changes take effect after a reboot. The firmware does not check the expiry dates of certificates.

## Web interface

Once connected to a network, the esPINDMD serves a web interface at `https://esPINDMD-xxxxxx.local` (or its IP address). It shows the state of the device, controls the display, offers all settings and the actions of the menu, and installs firmware updates.

### HTTPS

The web interface is only served using HTTPS, plain HTTP requests on port 80 are redirected. On the first boot, the esPINDMD generates an ECDSA P-256 key and a self-signed certificate for `esPINDMD-xxxxxx.local`, which are kept in the internal flash across reboots and updates. This takes a moment, the matrix shows `Generating HTTPS certificate` meanwhile. As the certificate is not signed by a known authority, the browser shows a warning on the first visit. Before accepting it, compare the SHA-256 fingerprint shown by the browser with the one printed on the serial console at boot and on the info screen (`i`) of the menu. The web interface shows it as well once trusted. The action `network/web/certificate/renew` generates a new certificate. Setting `network/web/certificate/p384` to `on` uses an ECDSA P-384 key instead, which is stronger against classical attacks but slows down every new connection, as the ESP32 has no ECC accelerator. A new certificate is generated on the next boot. Neither curve protects against quantum computers.

### Login

The web interface always requires a login. Out of the box, the user is `admin` with the password `esPINDMD`. As these are publicly known, logging in with the default password only allows choosing a new one, the web interface asks for it right away.

To skip this step, set the password beforehand, either using the menu or the configuration file:

```json
"network": {
  "web": {
    "username": "admin",
    "password": "a long password"
  }
}
```

The password is never stored. It is replaced by a salted PBKDF2-HMAC-SHA256 hash right away, which is only kept in the internal flash. A password in the `config.json` is hashed on boot and replaced by `null` in the file. The value of `password` in the file means:

| Value | Effect on the next boot |
|---|---|
| `null` or missing | Keeps the current password |
| `""` (empty) | Removes the password, the default password applies again and has to be changed on the next login |
| `"..."` | Sets the password, at least 8 characters |

The default password can't be set as a password. Changing the username or the password logs out all sessions, repeated failed logins lock the login for an increasing time.

After forgetting the password, there are two ways to reset it:

- Set `"password": ""` in the `config.json` on the SD card and reboot, the username is kept
- Run the action `network/web/login/reset` of the menu, or set `network/web/password` to `-`. The action also restores the username `admin`.

The page is embedded into the firmware. It is located in `web/index.html` and gzipped into the build by `scripts/web_assets.py`.

## Configuration

The configuration is stored in the internal flash of the esPINDMD, so it is available without a SD card. A `config.json` on the SD card is imported on every boot and overrides the stored configuration, which allows editing it on a computer. Saving the configuration also updates the `config.json`. Examples for all supported platforms can be found in the [configurations](configurations) directory.

### Passwords

Passwords are never written back to the `config.json`. A password set in the file, the menu or the web interface is processed on boot or right away, and the file then shows `null` instead. In the file, `null` or a missing value keeps the current password and `""` removes it.

| Setting | Stored as |
|---|---|
| `network/web/password` | Salted PBKDF2-HMAC-SHA256 hash, see [Login](#login) |
| `network/wifi/password` | The password itself, only in the internal flash. `""` connects to an open network. |
| `network/mqtt/credentials/password` | The password itself, only in the internal flash. |

The Wi-Fi and MQTT passwords can't be hashed, as the device has to present them itself. In particular, WPA3, which most current routers use alongside WPA2, needs the Wi-Fi password itself, so it can't be replaced by the WPA2 key derived from it either. Both are only kept in the internal flash and never written to the SD card, the same applies to a Wi-Fi password entered in the setup portal. The SSID (`network/wifi/ssid`) stays readable in the configuration file.

The configuration can also be changed using the menu on the serial console (115200 baud), e.g. using `pio device monitor`. Press Enter to open the menu, its structure follows the structure of the configuration file:

```
== esPINDMD configuration: /display/matrix ==
   1) panel/
   2) pins/
   3) brightness               90

  b) back  s) save  r) reboot  i) info  h) help  q) quit
esPINDMD:/display/matrix> 3
Brightness of the matrix
Current value: 90, allowed: 0-255
Enter the new value, an empty line keeps the current one
brightness> 120
```

Entries are selected by their number. Changes to the colour of the clock and the brightness are applied immediately, other changes take effect after saving (`s`) and rebooting (`r`). Besides the settings, the menu offers actions to reset the Wi-Fi credentials (`network/wifi/reset`), to set and sync the time (`application/clock/set`, `application/clock/sync`) and to check for and install firmware updates (`update/check`, `update/install`). The info screen (`i`) shows the current time and its source as well as the state of the light sensor and the real time clock.

## Time

The time zone (`application/clock/ntp/timezone`) is set as a POSIX time zone string, e.g. `CET-1CEST,M3.5.0,M10.5.0/3` for central Europe. The strings for all regions can be found in the [POSIX time zone database](https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv).

By default the time is synced with the NTP server (`application/clock/ntp/server`) every `application/clock/ntp/interval` minutes. For setups without internet access, NTP can be turned off using `application/clock/ntp/enable`. The time can also be set manually using the `application/clock/set` action of the menu:

```
esPINDMD:/application/clock> 3
Set the local date and time
Enter e.g. 2026-11-20 14:30, 14:30 or @1795000000 (UTC), an empty line cancels
set> 2026-11-20 14:30
Time set to 2026-11-20 14:30:00 CET
Stored in the RTC, kept across reboots
```

The time is entered as local time, seconds are optional and a time without a date keeps the current date. A UNIX timestamp prefixed with `@` sets the time in UTC, e.g. using `date +@%s` on a computer. With NTP enabled, a manually set time gets overridden on the next sync.

Without a real time clock, the time is unknown after powering on until it is synced with NTP or set manually, the clock shows `--:--` until then. With a real time clock connected, see [Real Time Clock](#real-time-clock), the time is restored from it on boot and is available right away, also without network.

## Firmware Updates

The esPINDMD checks for new firmware on boot and every few hours. If MQTT is enabled, the firmware shows up as an update entity in Home Assistant, which installs the update on request. Setting `update/auto` to `on` installs new firmware automatically as soon as it is found. The progress is shown on the matrix as well as in Home Assistant.

By default, the latest [GitHub release](https://github.com/niklasbhv/esPINDMD/releases) is used. Releases are created by pushing a version tag, e.g. `v0.1.0`, which builds the firmware for all platforms and publishes it together with a `manifest.json`.

To update from a local webserver instead, download the `manifest.json` and the `esPINDMD-*.bin` files of a release into a directory served by the webserver and set the URL of the manifest in the configuration:

```json
"update": {
  "url": "https://updates.home.example/espindmd/manifest.json",
  "interval": 6,
  "auto": false,
  "verify": true,
  "allow_http": false
}
```

The `interval` sets the hours between two checks, `0` only checks on boot.

### Verification of the update server

The `manifest.json` contains the SHA-256 hash of each firmware, which is checked before installing it. Verifying the server is what keeps others from providing a manifest with their own firmware, so `update/verify` is `on` by default:

- Unencrypted `http` URLs are refused for the manifest as well as for the firmware, unless allowed (see below). The log says so.
- An `https` server has to present a certificate of a public CA built into the firmware, as GitHub does, or of the own CA in `certs/ca.crt` on the SD card, e.g. for a local webserver with certificates of an own CA. The public CAs are tried first, the own CA if the server is not trusted by them.

Setting `update/allow_http` to `on` also allows plain `http` servers, e.g. a local webserver without certificates. As `http` has no certificates, these servers are not verified at all, `https` servers are still verified. Setting `update/verify` to `off` stops checking the certificates of `https` servers as well. In both cases, anyone in the network or on the way to the update server could install their own firmware, so the web interface asks for confirmation and shows a warning in the firmware status. A new firmware has to connect to the network (and to MQTT if enabled) within 5 minutes after the update, otherwise the previous firmware is restored. A restored firmware is not installed automatically again, a newer release or a manual installation is required.

## Hardware

The esPINDMD is designed around but not limited to the Adafruit Metro lineup. The following board is officially supported:

- Adafruit Metro ESP32-S3

Other boards work as well, as long as they meet the minimum requirements.

### Minimum Requirements

| Requirement | Minimum                                           |
|:------------|:--------------------------------------------------|
| Chip        | Dual core ESP32 or ESP32-S3                       |
| Flash       | 8MB                                               |
| PSRAM       | 2MB, e.g. an ESP32-WROVER or an ESP32-S3 `R2`/`R8` module |

Single core variants like the ESP32-S2 or the ESP32-C3 are not supported, neither are boards without PSRAM, e.g. those using an ESP32-WROOM or an ESP32-S3-MINI-1 module without PSRAM. This includes the Sparkfun IoT RedBoard ESP32, which was supported by earlier releases. The esPINDMD keeps several encrypted connections open at the same time, e.g. to the web interface, to the MQTT broker and to the update server, which together with the matrix need more memory than these boards have. Their builds are no longer published, so they don't receive updates anymore.

On the ESP32, the PSRAM of the module is connected to GPIO16 and GPIO17, these pins can't be used for the matrix or anything else.

The esPINDMD splits its work between both cores: one core only renders the clock, the date and the GIFs (reading them from the SD card, decoding and drawing them), the other one runs everything else next to the Wi-Fi, e.g. the web interface, MQTT, the menu, the sensors and the updates. This way, accessing the web interface or reconnecting to MQTT doesn't make the GIFs stutter. The info screen (`i`) of the menu and the web interface show how many GIF frames were drawn late, which shows up as stutter. Saving the configuration still pauses the GIFs for a moment, as it writes to the SD card and the internal flash.

The following pinouts are designed to be used with these boards as well as the Adafruit RGB Matrix Shield. Every other board will have the default column for its pin definitions.

### Matrix Pinout

| HUB75 | ESP32  | ESP32-S3 | Default |
|:-----:|:------:|:--------:|:-------:|
| R1    | GPIO4  | GPIO2    |         |
| G1    | GPIO13 | GPIO3    |         |
| B1    | GPIO14 | GPIO4    |         |
| R2    | GPIO16 | GPIO5    |         |
| G2    | GPIO17 | GPIO6    |         |
| B2    | GPIO25 | GPIO7    |         |
| E     | NC     | NC       | NC      |
| A     | GPIO33 | GPIO14   |         |
| B     | GPIO32 | GPIO15   |         |
| C     | Broken | GPIO16   |         |
| D     | Broken | GPIO17   |         |
| CLK   | GPIO26 | GPIO8    |         |
| LAT   | GPIO5  | GPIO10   |         |
| OE    | GPIO27 | GPIO9    |         |

### SD Reader Pinout

| SD Reader | ESP32  | ESP32-S3 | Default |
|:---------:|:------:|:--------:|:-------:|
| MISO      | GPIO23 | GPIO6    |         |
| MOSI      | GPIO19 | GPIO5    |         |
| CLK       | GPIO18 | GPIO7    |         |
| CS        | GPIO5  | GPIO4    |         |

### STEMMA QT / Qwiic Port

The optional light sensor and real time clock are connected to the I2C bus of the STEMMA QT / Qwiic port, they can be daisy chained. Both are detected on boot. The pins are set using `bus/i2c/pins/sda` and `bus/i2c/pins/scl`, if they are already used by the matrix or the SD reader, the bus is not started. Configurations of older firmware storing the pins at `sensor/light/pins` are migrated automatically.

| I2C | ESP32  | ESP32-S3 (Metro) | Default      |
|:---:|:------:|:----------------:|:------------:|
| SDA | GPIO21 | GPIO47           | SDA of board |
| SCL | GPIO22 | GPIO48           | SCL of board |

### Light Sensor

A BH1750 light sensor, e.g. the [Adafruit BH1750](https://www.adafruit.com/product/4681), can be connected to the STEMMA QT / Qwiic port to dim the matrix based on the ambient light. The sensor is optional, without it the brightness stays fixed.

With a sensor connected, `display/matrix/brightness` is used in bright light and the matrix is dimmed down to `display/matrix/dimming/min` in the dark. The full brightness is reached at `sensor/light/lux` lux (300 by default), lower values dim the matrix earlier. Setting `display/matrix/dimming/enable` to `off` turns the automatic brightness off while keeping the sensor readings, `sensor/light/enable` set to `off` ignores a connected sensor entirely. With MQTT enabled, the illuminance shows up as a sensor and the automatic brightness as a switch in Home Assistant, both only if a sensor is connected.

### Real Time Clock

A DS3231 real time clock, e.g. the [Adafruit DS3231 Precision RTC](https://www.adafruit.com/product/5188), can be connected to the STEMMA QT / Qwiic port to keep the time while the esPINDMD is powered off, using its backup battery. The time is stored in UTC, so changing the time zone does not affect it.

On boot, the time is restored from the real time clock. Every NTP sync and every manually set time updates the real time clock, which keeps it accurate. Without a recent NTP sync, the system time is corrected using the far more accurate real time clock once an hour. If the real time clock lost its time, e.g. due to an empty battery, this is reported on the serial console and the time is unknown until the next NTP sync or until it is set manually. Setting `rtc/enable` to `off` ignores a connected real time clock.

With MQTT enabled, the source of the time (`None`, `RTC`, `NTP` or `Manual`) shows up as a diagnostic sensor in Home Assistant, as well as the temperature of the real time clock if one is connected.

## License

This project is licensed under the [Apache 2.0 license](https://www.apache.org/licenses/LICENSE-2.0).
