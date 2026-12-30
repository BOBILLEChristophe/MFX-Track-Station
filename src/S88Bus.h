/*

   S88Bus.h

   S88 bus of the command station itself (board proto 2: J5, RJ45 S88-N,
   isolated by the ISO7741, outputs at 12 V by the TC4427, DATA back
   through the CD4050). The command station reads the modules (S88 AC,
   S88 DC, LDT RM-88-N...) as a central unit does: load (PS), reset, then
   16 clock pulses per module, every 20 ms.

   Each change: "S88 bus: contact n on/off" on the console, and an S88
   event (command 0x11, response bit) to Rocrail, as the Link S88 sends
   them: device 0, contacts 1 to 16 x number of modules (the L88 sends
   its own device identifier). At start-up (and after s<n>), the first two
   readings are ignored (the modules may return 1s), then the contacts
   already on are sent once.

   Number of modules: serial command s<n> (0 to 31, 0 = bus off), kept in
   /config/s88.json; s = state. Off on boards without an S88 bus.

*/

#pragma once

#include <Arduino.h>

namespace S88Bus
{
    // After ConfigStore::setup(): reads the number of modules, then a task
    // of low priority (core 0) reads the bus.
    void setup();

    // Number of modules (0 to 31), stored; 0 stops the reading
    bool setModules(uint8_t modules);
    uint8_t modules();

    // Console: state, contacts on
    void printStatus();
}
