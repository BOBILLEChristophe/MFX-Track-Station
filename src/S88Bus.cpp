/*

   S88Bus.cpp

*/

#include "S88Bus.h"
#include "Board.h"
#include "Centrale.h"
#include "ConfigStore.h"
#include "RxTask.h"
#include <ArduinoJson.h>

namespace
{
    constexpr const char *FILE_NAME = "s88";
    constexpr int FILE_VERSION = 1;
    constexpr uint8_t MAX_MODULES = 31;
    constexpr uint16_t MAX_CONTACTS = MAX_MODULES * 16;
    constexpr uint32_t CYCLE_MS = 20;
    constexpr uint32_t HALF_US = 20; // half period of the clock: long cables
    constexpr uint8_t CMD_S88_EVENT = 0x11;
    constexpr uint16_t DEVICE = 0;   // device identifier of the events

    volatile uint8_t sModules = 0;
    uint8_t sState[MAX_CONTACTS / 8 + 1];
    uint32_t sChanged[MAX_CONTACTS]; // time of the last change (ms)
    volatile uint32_t sCycles = 0, sEvents = 0;
    bool sFirst = true;
    volatile uint8_t sSkip = 2; // readings ignored after start-up or s<n>: the modules return 1s at first

    bool hasBus() { return S88_PS_PIN != GPIO_NUM_NC; }
    uint64_t mask(gpio_num_t pin) { return pin == GPIO_NUM_NC ? 0 : 1ULL << (int)pin; }

    bool isOn(uint16_t i) { return sState[i >> 3] & (1 << (i & 7)); }
    void setBit(uint16_t i, bool on)
    {
        if (on)
            sState[i >> 3] |= (1 << (i & 7));
        else
            sState[i >> 3] &= ~(1 << (i & 7));
    }

    void out(gpio_num_t pin, int level)
    {
        gpio_set_level(pin, level);
        delayMicroseconds(HALF_US);
    }

    // S88 event to Rocrail, as the Link S88: device, contact, old state,
    // new state, time (10 ms) in the old state
    void sendEvent(uint16_t contact, bool on, uint32_t heldMs)
    {
        const uint16_t hash = Centrale::hash();
        const uint32_t t = heldMs / 10 > 0xFFFF ? 0xFFFF : heldMs / 10;
        const uint8_t frame[13] = {0x00, (uint8_t)(CMD_S88_EVENT << 1 | 1), (uint8_t)(hash >> 8), (uint8_t)hash, 8,
                                   (uint8_t)(DEVICE >> 8), (uint8_t)DEVICE, (uint8_t)(contact >> 8), (uint8_t)contact,
                                   (uint8_t)(on ? 0 : 1), (uint8_t)(on ? 1 : 0), (uint8_t)(t >> 8), (uint8_t)t};
        sendToTcp(frame, sizeof(frame));
    }

    // One reading of the bus: load, reset, then shift
    void readBus(uint8_t modules)
    {
        const uint16_t n = modules * 16;
        out(S88_PS_PIN, 1);
        out(S88_CLK_PIN, 1); // load the inputs into the shift registers
        out(S88_CLK_PIN, 0);
        out(S88_RST_PIN, 1); // clear the latches of the inputs
        out(S88_RST_PIN, 0);
        out(S88_PS_PIN, 0);
        const uint32_t now = millis();
        const bool skip = sSkip > 0;
        for (uint16_t i = 0; i < n; i++)
        {
            if (i > 0)
            {
                out(S88_CLK_PIN, 1);
                out(S88_CLK_PIN, 0);
            }
            const bool on = gpio_get_level(S88_DATA_PIN);
            if (skip)
            {
                sChanged[i] = now;
                continue;
            }
            if (on != isOn(i) || (sFirst && on))
            {
                const uint32_t held = now - sChanged[i];
                setBit(i, on);
                sChanged[i] = now;
                sEvents = sEvents + 1;
                Serial.printf("S88 bus: contact %u %s\n", i + 1, on ? "on" : "off");
                sendEvent(i + 1, on, held);
            }
        }
        if (skip)
            sSkip = sSkip - 1;
        else
            sFirst = false;
        sCycles = sCycles + 1;
    }

    void s88Task(void *)
    {
        TickType_t last = xTaskGetTickCount();
        for (;;)
        {
            const uint8_t m = sModules;
            if (m > 0)
                readBus(m);
            vTaskDelayUntil(&last, pdMS_TO_TICKS(CYCLE_MS));
        }
    }

    void load()
    {
        JsonDocument doc;
        if (ConfigStore::load(FILE_NAME, doc))
        {
            const int m = doc["modules"] | 0;
            sModules = m >= 0 && m <= MAX_MODULES ? m : 0;
        }
    }
}

void S88Bus::setup()
{
    if (!hasBus())
        return;
    gpio_config_t o = {};
    o.pin_bit_mask = mask(S88_PS_PIN) | mask(S88_CLK_PIN) | mask(S88_RST_PIN);
    o.mode = GPIO_MODE_OUTPUT;
    gpio_config(&o);
    gpio_set_level(S88_PS_PIN, 0);
    gpio_set_level(S88_CLK_PIN, 0);
    gpio_set_level(S88_RST_PIN, 0);
    gpio_config_t i = {};
    i.pin_bit_mask = mask(S88_DATA_PIN);
    i.mode = GPIO_MODE_INPUT; // pull-down R27 (100k) on the isolated side
    gpio_config(&i);
    load();
    Serial.printf("S88 bus: %u module(s) (PS %d, CLK %d, RST %d, DATA %d)\n", sModules, S88_PS_PIN, S88_CLK_PIN,
                  S88_RST_PIN, S88_DATA_PIN);
    xTaskCreatePinnedToCore(s88Task, "S88Task", 3 * 1024, NULL, 2, NULL, 0);
}

uint8_t S88Bus::modules() { return sModules; }

bool S88Bus::setModules(uint8_t modules)
{
    if (!hasBus() || modules > MAX_MODULES)
        return false;
    sModules = 0; // the task stops reading during the change
    vTaskDelay(pdMS_TO_TICKS(2 * CYCLE_MS));
    memset(sState, 0, sizeof(sState));
    sFirst = true;
    sSkip = 2;
    sModules = modules;
    JsonDocument doc;
    doc["version"] = FILE_VERSION;
    doc["modules"] = modules;
    return ConfigStore::save(FILE_NAME, doc);
}

void S88Bus::printStatus()
{
    if (!hasBus())
    {
        Serial.println("S88 bus: none on this board");
        return;
    }
    Serial.printf("S88 bus: %u module(s), %lu readings, %lu changes, contacts on:", sModules,
                  (unsigned long)sCycles, (unsigned long)sEvents);
    bool any = false;
    for (uint16_t i = 0; i < sModules * 16; i++)
        if (isOn(i))
        {
            Serial.printf(" %u", i + 1);
            any = true;
        }
    Serial.println(any ? "" : " none");
}
