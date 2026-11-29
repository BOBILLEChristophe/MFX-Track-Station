/*

   Centrale.h


*/

#pragma once

#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

class Centrale
{
public:
    /*
     Origin of the UID of the command station (see setup()).
    */
    enum class UidSource : uint8_t
    {
        Stored, // NVS (namespace "centrale", key "uid")
        Legacy, // 0x476BB7DC, kept for a board that already registered locomotives
        Mac,    // 0x47 followed by the last 3 bytes of the MAC address
        User    // given by the console (Z) or the web page
    };

private:
    static uint32_t m_uid;
    static UidSource m_uidSource;
    static volatile uint16_t m_hash;
    static volatile uint8_t m_hashChanges;
    static uint16_t m_counter;
    static gpio_num_t EN_pin;
    static gpio_num_t RST_pin;   // TRK_RST: CLR of the protection latch (GPIO_NUM_NC: none)
    static gpio_num_t FAULT_pin; // FAULT: Q of the latch
    static volatile bool m_power;
    static volatile bool m_overload;
    static volatile uint32_t m_powerOnMs;
    static portMUX_TYPE m_mux;

public:
    /*
     Compteur de réinscription MFX diffusé avec l'UID de la centrale (Krauss 3.2.6).
     Un décodeur qui voit changer ce compteur oublie son adresse et se réinscrit :
     il ne doit donc changer que sur demande explicite.
     5 est la valeur que diffusaient les versions <= 0.9.2 avec 4 locos déclarées :
     la garder par défaut évite une réinscription de toutes les locos à la mise à jour.
    */
    static const uint16_t DEFAULT_MFX_COUNTER = 5;

    /*
     UID of the command station on the CAN bus and in the mfx broadcast
     (Krauss 3.2.6). It must not change once locomotives are registered:
     a decoder that hears another UID registers again.
     setup() takes, in this order:
       1. the UID stored in the NVS (namespace "centrale", key "uid");
       2. LEGACY_UID, the UID written in the program up to version 0.9.x,
          if locomotives are already kept in the NVS (namespace "locos"):
          they stay registered;
       3. 0x47 followed by the last 3 bytes of the MAC address: one UID per
          board, without any setting.
     The UID found is then stored. The hash of the CAN identifiers is
     computed from it (hashOf()).
    */
    static const uint32_t LEGACY_UID = 0x476BB7DC;
    static const uint8_t UID_PREFIX = 0x47; // 'G', as the UID of a Gleisbox

    Centrale() = delete;
    static uint32_t gUid();
    static UidSource uidSource();
    static const char *uidSourceName();
    // 0x47 followed by the last 3 bytes of the MAC address of this board
    static uint32_t macUid();
    // A device UID can be used: outside the Loc-ID range (0..0xFFFF), not
    // 0xFFFFFFFF (CS2 CAN protocol 2.0, 1.3.1)
    static bool isValidUid(uint32_t uid);
    // Stores a new UID in the NVS (the hash follows). Every decoder will
    // register again: restart afterwards. false: UID not valid.
    static bool setUid(uint32_t uid);

    /*
     Hash of the CAN identifiers (CS2 CAN protocol 2.0, 1.2.4): 16 high
     bits XOR 16 low bits of the UID, bits 7..9 = 0b110, 13 bits of the
     XOR kept. Same result as the Link S88 and the S88 gateway on a real
     bus (UID 53385727 -> hash 231F, 43420000 -> 1B42).
    */
    static uint16_t hash();
    static uint16_t hashOf(uint32_t uid);
    static uint16_t shapeHash(uint16_t value);
    /*
     Called for every frame received (CAN bus, Rocrail). A frame of another
     device with our hash: a new hash is chosen (the UID stays). Left out:
     the streams, whose hash field is a packet number or the hash of the
     receiver (0x1B, 0x1D, 0x21), and the answers of Rocrail (it may echo
     a request with its hash).
    */
    static void checkHash(const uint8_t *frame13, bool fromRocrail);
    static uint8_t hashChanges();

    static uint16_t counter();
    static void setCounter(uint16_t); // mémorisé en NVS
    static void setup(gpio_num_t EN);
    static void setPower(bool);
    static bool power();
    // Durée depuis la dernière mise sous tension de la voie (ms), 0 si coupée
    static uint32_t poweredForMs();
    static void setOverload(); // coupe la voie et mémorise la surcharge
    static bool overload();

    /*
     Protection matérielle de la carte proto 2 (LM393 + bascule 74HC74) :
     au-delà de 4,1 A, la bascule se verrouille (FAULT = 1) et met ENABLE du
     L6203 à 0 par D7, en quelques µs, sans le logiciel. TRK_RST (CLR de la
     bascule) à 0 la remet à zéro et la tient inactive ; à 1, elle est armée.
     setPower(true) la remet à zéro (impulsion basse) puis l'arme, avant ENABLE.
     protectionTripped() : FAULT lu, la surveillance du courant en fait une
     surcharge (voie coupée jusqu'au prochain Go, comme la mesure logicielle).
    */
    static void setupProtection(gpio_num_t rst, gpio_num_t fault);
    static bool hasProtection();
    static bool protectionTripped();
};
