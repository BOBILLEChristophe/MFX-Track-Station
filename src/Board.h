/*

   Board.h

   Pins of the board, chosen at build time:
     - default (environment esp32dev): the current prototype;
     - BOARD_PROTO2 (environment proto2, platformio.ini): the KiCad board
       "MFX Track Station proto 2" (Christophe Bobille, Thierry Dussart,
       November 2026), with:
         . the H-bridge commands through SN74HCT08N AND gates, whose second
           input is CUTOUT_GATE (GPIO 14): RailCom cutout (RailCom.h);
         . the hardware overcurrent protection (LM393 + 74HC74 latch):
           TRK_RST (GPIO 23) clears / arms the latch, FAULT (GPIO 39)
           reads it (Centrale.h);
         . the shunt R10 // R11 = 0.11 ohm (2 x 0.22 ohm, current
           measurement, CurrentMonitor.h).

   GPIO_NUM_NC: not on this board (the matching function is off).

*/

#pragma once

#include "driver/gpio.h"

#if defined(BOARD_PROTO2)

#define BOARD_NAME "proto 2 (KiCad)"
static const gpio_num_t IN1_PIN = GPIO_NUM_19;             // TRK_IN1 -> IC1 (AND) -> IN1 of the L6203
static const gpio_num_t IN2_PIN = GPIO_NUM_18;             // TRK_IN2 -> IC1 (AND) -> IN2 of the L6203
static const gpio_num_t EN_PIN = GPIO_NUM_13;              // TRK_EN -> R20 -> ENABLE of the L6203 (R21 to GND)
static const gpio_num_t CURRENT_PIN = GPIO_NUM_36;         // I_ADC (R14 + C1)
static const gpio_num_t FEEDBACK_PIN_BOARD = GPIO_NUM_32;  // FB_OUT, comparator MCP6541 (IC3)
static const gpio_num_t CAN_RX_PIN = GPIO_NUM_4;
static const gpio_num_t CAN_TX_PIN = GPIO_NUM_5;
static const gpio_num_t CUTOUT_PIN = GPIO_NUM_14;          // CUTOUT_GATE: 0 = both half-bridges low (RailCom)
static const gpio_num_t TRK_RST_PIN = GPIO_NUM_23;         // CLR of the 74HC74: 0 = latch cleared, 1 = armed
static const gpio_num_t FAULT_PIN = GPIO_NUM_39;           // Q of the 74HC74: 1 = overcurrent latched
static const gpio_num_t SCOPE_PIN = GPIO_NUM_16;           // free pin for an oscilloscope (25 is S88 PS here)
// S88 bus of the board (J5, RJ45 S88-N), isolated: ISO7741 (IC4), drivers
// TC4427 at 12 V (IC8, IC10), DATA back through CD4050 (IC9). No inversion.
static const gpio_num_t S88_PS_PIN = GPIO_NUM_25;          // load (PS)
static const gpio_num_t S88_CLK_PIN = GPIO_NUM_26;         // clock
static const gpio_num_t S88_RST_PIN = GPIO_NUM_33;         // reset
static const gpio_num_t S88_DATA_PIN = GPIO_NUM_27;        // data (input)
// Current measurement: shunt R10 // R11 = 0.11 ohm, i.e. 1150 mV/A measured
// on the prototype with 0.5 ohm (branch courant, 12 Nov 2026) x 0.11 / 0.5.
// To be calibrated on the board as on the prototype. Software threshold
// under the hardware one (LM393 IC6: 0.447 V / 0.11 ohm = 4.06 A), and under
// the saturation of the measurement.
#define BOARD_CURRENT_MV_PER_A 253
#define BOARD_MAX_CURRENT_MA 3000

#else

#define BOARD_NAME "prototype"
static const gpio_num_t IN1_PIN = GPIO_NUM_27;
static const gpio_num_t IN2_PIN = GPIO_NUM_33;
static const gpio_num_t EN_PIN = GPIO_NUM_32;
static const gpio_num_t CURRENT_PIN = GPIO_NUM_36;
static const gpio_num_t FEEDBACK_PIN_BOARD = GPIO_NUM_26;
static const gpio_num_t CAN_RX_PIN = GPIO_NUM_4;
static const gpio_num_t CAN_TX_PIN = GPIO_NUM_5;
static const gpio_num_t CUTOUT_PIN = GPIO_NUM_NC;          // no RailCom cutout
static const gpio_num_t TRK_RST_PIN = GPIO_NUM_NC;         // no hardware protection
static const gpio_num_t FAULT_PIN = GPIO_NUM_NC;
static const gpio_num_t SCOPE_PIN = GPIO_NUM_25;
static const gpio_num_t S88_PS_PIN = GPIO_NUM_NC;          // no S88 bus on the board
static const gpio_num_t S88_CLK_PIN = GPIO_NUM_NC;
static const gpio_num_t S88_RST_PIN = GPIO_NUM_NC;
static const gpio_num_t S88_DATA_PIN = GPIO_NUM_NC;

#endif
