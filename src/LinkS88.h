/*

   LinkS88.h

   Märklin Link S88 (L88, 60883) on the CAN bus, without a Central Station.
   The command station does what a CS2 or CS3 does with it: finds it, wakes
   it up if it sleeps, gives it its identifier, reads the descriptions of
   its settings, applies the settings kept in /config/l88.json, and changes
   them from the web page or the console. One L88 is followed (the first
   one found).

     1. Search (every 3 s while absent): bootloader query (0x1B, no data)
        and ping (0x18). A sleeping L88 answers the bootloader query with
        its UID (53 38 ..: "S8"); an awake one answers the ping (device
        type 0x0040). Then a ping every 10 s: absent after 31 s without an
        answer.
     2. Wake-up of a sleeping L88 (as wake-up-links88 of Gerd Bertelsmann,
        github.com/GBert/railroad): 0x1B UID E4, 0x1B UID 11, system 0x0C
        "identifier" (with the response bit, as a CS2 sends it), ping.
     3. SETTLE_MS (5 s) after its first answer: identifier again (system
        0x0C), then the descriptions (command 0x1D, lib/L88Desc): each one
        read twice and kept only when both copies match. Just after being
        powered, the L88 answers the ping but sends its descriptions late
        and several times, and once sent a wrong value (bench, Railuino
        LinkS88, 1 December 2026).
     4. The settings kept in /config/l88.json that differ from those read
        are sent (system 0x0B channel value; the L88 answers 0B ch 01
        accepted or 0B ch 00 refused). The command station is the master,
        as a CS2: an L88 replaced, or reset, gets them again.

   Every frame goes out with the hash of the command station
   (Centrale::hash()), 10 ms apart.

   Settings of firmware 1.0 (channel numbers): 1 mode of inputs 1-16 (0
   single, 1 keyboard matrix), 2-4 modules on bus 1-3 (0-31), 5-7 cycle of
   bus 1-3 (10-1000 ms), 8 S88 bit time (100-1000 us), 9 cycle of inputs
   1-16 (10-1000 ms), 10 keyboard cycle (10-100 ms), 11-12 keyboard columns
   (0-8) and rows (0-15). The page is built from the descriptions: a later
   firmware with other settings is shown as it describes them.

   Identifier: the "device" of its S88 events (2 bytes). By default the last
   byte of its UID (L88 53388A8A -> 138), as Railuino does; can be changed
   (web page), for instance to keep the number of a replaced L88 in Rocrail.

   Contacts (S88 events, command 0x11 R): 1-16 the inputs of the L88
   (101-164 in keyboard matrix mode), 1001-1496 bus 1, 2001-2496 bus 2,
   3001-3496 bus 3, 16 per module in the order of the chain. Like every
   frame of the bus, they go to Rocrail (RxTask).

   Hardware: the L88 on the mini-DIN 7 socket J9, 18 to 19 V DC on pin 1
   (the power supply of the command station, through the fuse F2, as on a
   Märklin layout: "at least 18 V to 19 V DC", Märklin Magazin 06/2021;
   its 5 V / 12 V switch is the supply of its S88 modules, made by the
   L88 itself; it ran with 12 V on the bench, under-supplied), and the
   ground of its first S88 module tied
   to the track rail 0.

   File /config/l88.json:
     {"version": 2, "identifier": 0, "settings": {"2": 1, "5": 100}}
   (settings: channel -> value, only those set by the user). Version 1
   ({"bus": [1, 0, 1], "cycleMs": 10}) is read as channels 2-4 and 5-7.

*/

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace LinkS88
{
    static const uint32_t SETTLE_MS = 5000;

    // Reads /config/l88.json. After ConfigStore::setup() and CanBus::setup().
    void setup();

    // Every frame received from the bus (13 bytes, format of CanBus), from
    // the task RxTask.
    void onBusFrame(const uint8_t *f);

    // Search, presence, descriptions, queue of the frames to send (10 ms
    // apart): from RxTask, at every pass of its loop.
    void loop();

    // Changes a setting and keeps it in /config/l88.json. From any task.
    // Returns nullptr, or an error message (unknown channel, out of range).
    const char *setChannel(uint8_t channel, uint16_t value);

    // Identifier of the S88 events, 1-65535, 0: last byte of the UID.
    // Kept, and sent at once if the L88 is there.
    bool setIdentifier(uint16_t identifier);

    // Reads the descriptions again
    void reload();

    // Console K: number of S88 modules on the buses 1, 2, 3 (channels
    // 2-4) and cycle time of every bus (channels 5-7, 0: unchanged)
    bool configure(uint8_t bus1, uint8_t bus2, uint8_t bus3, uint16_t cycleMs);

    // Console: state
    void printStatus();

    // For the web page: {"present", "state" (absent, settling, reading,
    // ready, failed), "uid", "version", "article", "serial", "name",
    // "identifier" (0: auto), "device" (identifier in use), "deviceSeen"
    // (in its events, 0: none yet), "progress", "total", "events" (count),
    // "channels": [{"n", "type", "label", "unit", "low", "high", "value",
    // "choices", "stored"}], "contacts": [{"n", "s"}], "log": [{"ago",
    // "n", "s", "d", "dev"}] newest first, "last": {"n", "v", "ok"}}
    void status(JsonObject out);
}
