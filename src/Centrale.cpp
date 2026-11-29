/*

  Centrale.cpp


*/

#include "Centrale.h"
#include <Preferences.h>
#include "rom/ets_sys.h" // ets_delay_us
#include "esp_random.h"

uint32_t Centrale::m_uid = 0;
Centrale::UidSource Centrale::m_uidSource = Centrale::UidSource::Mac;
volatile uint16_t Centrale::m_hash = 0;
volatile uint8_t Centrale::m_hashChanges = 0;
uint16_t Centrale::m_counter = Centrale::DEFAULT_MFX_COUNTER;
gpio_num_t Centrale::EN_pin = GPIO_NUM_0;
gpio_num_t Centrale::RST_pin = GPIO_NUM_NC;
gpio_num_t Centrale::FAULT_pin = GPIO_NUM_NC;
volatile bool Centrale::m_power = false;
volatile uint32_t Centrale::m_powerOnMs = 0;
volatile bool Centrale::m_overload = false;
portMUX_TYPE Centrale::m_mux = portMUX_INITIALIZER_UNLOCKED;

static const char *NVS_NAMESPACE = "centrale";
static const char *NVS_COUNTER_KEY = "mfxCounter";
static const char *NVS_UID_KEY = "uid";

uint32_t Centrale::gUid()
{
    return m_uid;
}

Centrale::UidSource Centrale::uidSource()
{
    return m_uidSource;
}

const char *Centrale::uidSourceName()
{
    switch (m_uidSource)
    {
    case UidSource::Stored:
        return "stored";
    case UidSource::Legacy:
        return "former UID, locomotives already registered";
    case UidSource::User:
        return "given";
    default:
        return "MAC address";
    }
}

uint32_t Centrale::macUid()
{
    // The first 3 bytes of the MAC are those of the maker (Espressif), the
    // same on every board. getEfuseMac(): byte 0 of the MAC in bits 0..7.
    const uint64_t mac = ESP.getEfuseMac();
    return (uint32_t)UID_PREFIX << 24 | (uint32_t)((mac >> 24) & 0xFF) << 16 | (uint32_t)((mac >> 32) & 0xFF) << 8 |
           (uint32_t)((mac >> 40) & 0xFF);
}

bool Centrale::isValidUid(uint32_t uid)
{
    return uid > 0xFFFF && uid != 0xFFFFFFFF;
}

bool Centrale::setUid(uint32_t uid)
{
    if (!isValidUid(uid))
        return false;
    Preferences prefs;
    if (!prefs.begin(NVS_NAMESPACE, false))
        return false;
    const bool ok = prefs.putULong(NVS_UID_KEY, uid) == sizeof(uint32_t);
    prefs.end();
    if (ok)
    {
        m_uid = uid;
        m_uidSource = UidSource::User;
        m_hash = hashOf(uid);
    }
    return ok;
}

uint16_t Centrale::shapeHash(uint16_t h)
{
    return (uint16_t)(((h << 3) & 0xFC00) | 0x0300 | (h & 0x007F));
}

uint16_t Centrale::hashOf(uint32_t uid)
{
    return shapeHash((uint16_t)((uid >> 16) ^ (uid & 0xFFFF)));
}

uint16_t Centrale::hash()
{
    return m_hash;
}

uint8_t Centrale::hashChanges()
{
    return m_hashChanges;
}

void Centrale::checkHash(const uint8_t *f, bool fromRocrail)
{
    const uint16_t h = (uint16_t)f[2] << 8 | f[3];
    if (h != m_hash)
        return;
    const uint8_t cmd = f[1] >> 1;
    const bool response = f[1] & 1;
    // Packet numbers (status data 0x1D, update 0x1B) or hash of the
    // receiver (config data stream 0x21 answering a request)
    if (cmd == 0x1B || cmd == 0x1D || cmd == 0x21)
        return;
    if (fromRocrail && response)
        return;
    const uint16_t old = m_hash;
    uint16_t next;
    do
        next = shapeHash((uint16_t)esp_random());
    while (next == old || next == 0x0300); // 0x0300: pings of the master (RxTask)
    m_hash = next;
    if (m_hashChanges < 255)
        m_hashChanges++;
    Serial.printf("CAN: hash %04X used by another device (%s, command 0x%02X), new hash %04X\n", old,
                  fromRocrail ? "Rocrail" : "bus", cmd, next);
}

uint16_t Centrale::counter()
{
    return m_counter;
}

void Centrale::setCounter(uint16_t value)
{
    m_counter = value;
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, false))
    {
        prefs.putUShort(NVS_COUNTER_KEY, value);
        prefs.end();
    }
}

void Centrale::setup(gpio_num_t EN)
{
    EN_pin = EN;

    // Read-write: a read-only open fails (and logs an error) while the
    // namespace does not exist yet, i.e. on the first boot.
    Preferences prefs;
    if (prefs.begin(NVS_NAMESPACE, false))
    {
        m_counter = prefs.getUShort(NVS_COUNTER_KEY, DEFAULT_MFX_COUNTER);
        m_uid = prefs.getULong(NVS_UID_KEY, 0);
        prefs.end();
    }

    // UID: stored, else the former one if locomotives are registered with
    // it, else from the MAC address. Then stored.
    if (isValidUid(m_uid))
        m_uidSource = UidSource::Stored;
    else
    {
        bool locos = false;
        Preferences store;
        if (store.begin("locos", false)) // namespace of LocoStore
        {
            locos = store.isKey("list3") || store.isKey("list2") || store.isKey("list");
            store.end();
        }
        m_uid = locos ? LEGACY_UID : macUid();
        m_uidSource = locos ? UidSource::Legacy : UidSource::Mac;
        if (prefs.begin(NVS_NAMESPACE, false))
        {
            prefs.putULong(NVS_UID_KEY, m_uid);
            prefs.end();
        }
    }
    m_hash = hashOf(m_uid);
    Serial.printf("Command station UID %08lX (%s), CAN hash %04X\n", (unsigned long)m_uid, uidSourceName(),
                  m_hash);

    // gpio_config: also selects the GPIO function of the pad (GPIO 13 of the
    // board proto 2 is a JTAG pin at reset)
    gpio_config_t io = {};
    io.pin_bit_mask = 1ULL << EN_pin;
    io.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io);
    gpio_set_level(EN_pin, LOW);
}

/*
 Appelée par Rocrail (Stop / Go). Un Go est le seul moyen de sortir d'une surcharge.
*/
void Centrale::setPower(bool power)
{
    const bool wasOn = m_power;
    portENTER_CRITICAL(&m_mux);
    m_power = power;
    if (power)
        m_overload = false;
    if (power && !wasOn)
        m_powerOnMs = millis();
    if (power && RST_pin != GPIO_NUM_NC)
    {
        // Latch of the hardware protection cleared (pulse on CLR), then armed
        gpio_set_level(RST_pin, LOW);
        ets_delay_us(2);
        gpio_set_level(RST_pin, HIGH);
    }
    gpio_set_level(EN_pin, power ? HIGH : LOW);
    portEXIT_CRITICAL(&m_mux);
    Serial.printf("power %s\n", power ? "on" : "off");
}

bool Centrale::power()
{
    return m_power;
}

uint32_t Centrale::poweredForMs()
{
    if (!m_power)
        return 0;
    const uint32_t d = millis() - m_powerOnMs;
    return d ? d : 1;
}

/*
 Appelée par la surveillance du courant. La voie reste coupée jusqu'au prochain Go.
*/
void Centrale::setOverload()
{
    portENTER_CRITICAL(&m_mux);
    gpio_set_level(EN_pin, LOW);
    m_power = false;
    m_overload = true;
    portEXIT_CRITICAL(&m_mux);
}

bool Centrale::overload()
{
    return m_overload;
}

void Centrale::setupProtection(gpio_num_t rst, gpio_num_t fault)
{
    RST_pin = rst;
    FAULT_pin = fault;
    if (RST_pin != GPIO_NUM_NC)
    {
        // Latch held cleared until the first Go (R46 pulls it low as well)
        gpio_config_t io = {};
        io.pin_bit_mask = 1ULL << RST_pin;
        io.mode = GPIO_MODE_OUTPUT;
        gpio_config(&io);
        gpio_set_level(RST_pin, LOW);
    }
    if (FAULT_pin != GPIO_NUM_NC)
    {
        // GPIO 39: input only, no pull-up, driven by the 74HC74
        gpio_config_t io = {};
        io.pin_bit_mask = 1ULL << FAULT_pin;
        io.mode = GPIO_MODE_INPUT;
        gpio_config(&io);
    }
}

bool Centrale::hasProtection()
{
    return RST_pin != GPIO_NUM_NC && FAULT_pin != GPIO_NUM_NC;
}

bool Centrale::protectionTripped()
{
    return FAULT_pin != GPIO_NUM_NC && gpio_get_level(FAULT_pin) == 1;
}
