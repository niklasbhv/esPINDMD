// Basic: fills the panel with red, green, blue and white in turn, two
// seconds each, and reports every upload on the serial console.
#include <Arduino.h>
#include <SM16380_DMA.h>

#include "ExamplePins.h"

SM16380Panel panel;

void setup() {
  Serial.begin(115200);
  delay(1000);
  if (!panel.begin(PINS, exampleLayout())) {
    Serial.print("Basic: begin() failed\r\n");
    return;
  }
  Serial.printf("Basic: %dx%d panel started\r\n", panel.width(), panel.height());
}

void loop() {
  static const uint16_t colours[] = {SM16380Panel::color(255, 0, 0), SM16380Panel::color(0, 255, 0),
                                     SM16380Panel::color(0, 0, 255), SM16380Panel::color(255, 255, 255)};
  static const char *names[] = {"red", "green", "blue", "white"};
  static int i = 0;
  panel.fill(colours[i]);
  panel.show();
  SM16380Stats stats = panel.stats();
  Serial.printf("Basic: %s, %u uploads, %u restarts, %u overflows\r\n", names[i], (unsigned)stats.uploads, (unsigned)stats.restarts,
                (unsigned)stats.overflows);
  i = (i + 1) % 4;
  delay(2000);
}
