# esPINDMD Extension Shield

The esPINDMD Extension Shield is an extension board for the Adafruit RGB Matrix Shield. It enables the following features for the esPINDMD:

- Support for SD as well as micro SD cards
- Logic Level Shifters for reliable operation
- Support for 64x64 matrices
- Support for Ethernet
- Support for a real time clock
- Support for adressable LEDs

This full set of features is only available when using the Adafruit Metro ESP32-S3 board.

The esPINDMD can be build without this extension board, if you do not care about the above features.
Do note that you'll be limited in your choice of board without the extension shield. The Adafruit Metro ESP32-S3 is recommended for this scenario.

The extension board is currently in a alpha development phase at best so do expect the features to be incomplete and to change over time.

## Pinout

### Matrix Pinout

| HUB75 | ESP32-S3 |
|:-----:|:--------:|
| R1    | GPIO2    |
| G1    | GPIO3    |
| B1    | GPIO4    |
| R2    | GPIO5    |
| G2    | GPIO6    |
| B2    | GPIO7    |
| E     | GPIO0    |
| A     | GPIO13   |
| B     | GPIO12   |
| C     | GPIO11   |
| D     | GPIO1    |
| CLK   | GPIO8    |
| LAT   | GPIO10   |
| OE    | GPIO9    |

### SD Reader Pinout

| SD Reader | ESP32-S3 |
|:---------:|:--------:|
| MISO      | GPIO21   |
| MOSI      | GPIO42   |
| CLK       | GPIO39   |
| CS        | GPIO14   |

### Real Time Clock Pinout

| RTC | ESP32-S3 |
|:---:|:--------:|
| SDA | GPIO47   |
| SCL | GPIO48   |

### Ethernet Controller Pinpout

| Ethernet Controller | ESP32-S3 |
|:-------------------:|:--------:|
| MISO                | GPIO1    |
| MOSI                | GPIO18   |
| CLK                 | GPIO17   |
| CS                  | GPIO16   |
| INT                 | GPIO48   |
| RST                 | GPIO47   |
