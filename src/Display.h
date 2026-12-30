/*

   Display.h

   OLED screen 1.3" I2C of the command station (U3 on the board proto 2):
   VCC 3V3, GND, SCL GPIO 22, SDA GPIO 21, address 0x3C, controller SH1106
   (build flag -DOLED_SSD1306 for a 0.96" screen with an SSD1306).

   First step: name of the command station and its address on the network
   (WiFi of the house or access point), redrawn when they change. Without a
   screen on the bus I2C, nothing is done (message on the console).

*/

#pragma once

namespace Display
{
    // At start-up, before WifiSetup::setup(): shows "Démarrage", then a task
    // of low priority (core 0) shows the address once known.
    void setup();
}
