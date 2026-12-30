/*

   Display.cpp

*/

#include "Display.h"
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>

namespace
{
    constexpr uint8_t SDA_PIN = 21;
    constexpr uint8_t SCL_PIN = 22;
    constexpr uint8_t OLED_ADDRESS = 0x3C;
    constexpr uint32_t REFRESH_MS = 1000;

#if defined(OLED_SSD1306)
    U8G2_SSD1306_128X64_NONAME_F_HW_I2C sOled(U8G2_R0, U8X8_PIN_NONE);
#else
    U8G2_SH1106_128X64_NONAME_F_HW_I2C sOled(U8G2_R0, U8X8_PIN_NONE);
#endif

    // Three lines: title, mode (WiFi / access point), address
    void draw(const String &mode, const String &address)
    {
        sOled.clearBuffer();
        sOled.setFont(u8g2_font_6x12_tf);
        sOled.drawUTF8(0, 10, "MFX-Track-Station");
        sOled.drawHLine(0, 13, 128);
        sOled.drawUTF8(0, 30, mode.c_str());
        sOled.setFont(u8g2_font_7x14B_tf);
        sOled.drawUTF8(0, 52, address.c_str());
        sOled.sendBuffer();
    }

    void displayTask(void *)
    {
        String lastMode, lastAddress;
        for (;;)
        {
            String mode, address;
            if (WiFi.status() == WL_CONNECTED)
            {
                mode = "WiFi " + WiFi.SSID();
                address = WiFi.localIP().toString();
            }
            else if (WiFi.getMode() & WIFI_AP)
            {
                mode = "Point d'accès";
                address = WiFi.softAPIP().toString();
            }
            else
            {
                mode = "Connexion WiFi...";
                address = "";
            }
            if (mode != lastMode || address != lastAddress)
            {
                draw(mode, address);
                lastMode = mode;
                lastAddress = address;
            }
            vTaskDelay(pdMS_TO_TICKS(REFRESH_MS));
        }
    }
}

void Display::setup()
{
    Wire.begin(SDA_PIN, SCL_PIN);
    Wire.beginTransmission(OLED_ADDRESS);
    if (Wire.endTransmission() != 0)
    {
        Serial.printf("OLED: no screen at 0x%02X (SDA %u, SCL %u)\n", OLED_ADDRESS, SDA_PIN, SCL_PIN);
        return;
    }
    sOled.setI2CAddress(OLED_ADDRESS << 1); // U8g2: address on 8 bits
    sOled.begin();
    draw("Démarrage...", "");
    Serial.println("OLED: screen found");
    xTaskCreatePinnedToCore(displayTask, "DisplayTask", 3 * 1024, NULL, 1, NULL, 0);
}
