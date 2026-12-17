// VBT_Waveshare_S3.inu
// VBT / Waveshare ESP32-S3-Touch-AMOLED-2.06
// Avaa tämä tiedosto omassa VBT_Waveshare_S3-kansiossaan Arduino IDE:ssä.
// Lue ensin LUE_MINUT.txt. Kortiksi ESP32S3 Dev Module, USB CDC On Boot = Enabled.
#include <Arduino.h>
#include <sdkconfig.h>
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
# if defined(ARDUINO_BOARD)
#  pragma message("VBT: ARDUINO_BOARD = " ARDUINO_BOARD)
# endif
# error "VBT tarvitsee ESP32-S3:n. Valitse Tools > Board > esp32 > ESP32S3 Dev Module."
#endif
#include <Wire.h>
#include <WiFi.h>
#include <Arduino_GFX_Library.h>
#include "VbtWatch.h"

void setup() {
  device::begin();
}
void loop() {
  device::update();
}
