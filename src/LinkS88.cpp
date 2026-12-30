/*

   LinkS88.cpp

   See LinkS88.h.

*/

#include "LinkS88.h"
#include "CanBus.h"
#include "Centrale.h"
#include "ConfigStore.h"
#include <L88Desc.h>

namespace LinkS88
{
    static const uint8_t CMD_SYSTEM = 0x00;
    static const uint8_t CMD_S88_EVENT = 0x11;
    static const uint8_t CMD_PING = 0x18;
    static const uint8_t CMD_BOOTLOADER = 0x1B;
    static const uint8_t SUB_CONFIG = 0x0B; // system: value of a setting
    static const uint8_t SUB_IDENT = 0x0C;  // system: identifier
    static const uint16_t L88_UID_HIGH = 0x5338; // "S8"
    static const uint16_t DEVICE_L88 = 0x0040;   // device type in the ping answer
    static const uint32_t SEARCH_MS = 3000;
    static const uint32_t PRESENCE_MS = 10000;
    static const uint32_t LOST_MS = 31000;
    static const uint32_t RETRY_READ_MS = 3000;
    static const uint32_t GAP_MS = 10;
    static const uint8_t MAX_CHANNEL = 32;   // channel numbers kept in the file: 1..32
    static const uint8_t MAX_CONTACTS = 96;  // contacts shown on the page
    static const uint8_t MAX_EVENTS = 12;    // last events shown on the page
    static const char *FILE_NAME = "l88";    // /config/l88.json
    static const uint8_t FILE_VERSION = 2;

    static SemaphoreHandle_t sLock = nullptr;
    static void lock() { xSemaphoreTake(sLock, portMAX_DELAY); }
    static void unlock() { xSemaphoreGive(sLock); }

    // Settings kept in the file (channel -> value), identifier
    static bool sStoredSet[MAX_CHANNEL + 1];
    static uint16_t sStored[MAX_CHANNEL + 1];
    static uint16_t sIdentifier = 0; // 0: last byte of the UID

    // The L88 followed
    static uint32_t sUid = 0;
    static bool sPresent = false;
    static uint8_t sVersion[2] = {0, 0};
    static uint32_t sSinceMs = 0;      // first answer (settle)
    static uint32_t sLastAnswerMs = 0;
    static uint32_t sLastSearchMs = 0;
    static bool sSettled = false;      // identifier sent, descriptions asked
    static uint32_t sFailedMs = 0;
    static uint16_t sDevice = 0;       // identifier seen in its events (0: none yet)

    // Requests from other tasks, done by loop() (RxTask)
    static volatile bool sWantReload = false;
    static volatile bool sWantIdentifier = false;
    static volatile uint32_t sWantSet = 0; // bit n: send the stored value of channel n

    // Answer to the last setting
    static int16_t sLastChannel = -1;
    static uint16_t sLastValue = 0;
    static int8_t sLastOk = -1; // 1 accepted, 0 refused, -1 waiting
    static uint16_t sPending[MAX_CHANNEL + 1];

    struct Contact
    {
        uint16_t n;
        uint8_t s;
    };
    static Contact sContacts[MAX_CONTACTS];
    static uint8_t sContactCount = 0;
    struct Event
    {
        uint32_t ms;
        uint16_t n, d, dev;
        uint8_t s;
    };
    static Event sEvents[MAX_EVENTS];
    static uint8_t sEventCount = 0, sEventNext = 0;
    static uint32_t sEventTotal = 0;

    // Frames to send, 10 ms apart (RxTask only)
    static const uint8_t QUEUE = 24;
    static uint8_t sQueue[QUEUE][13];
    static uint8_t sHead = 0, sTail = 0;
    static uint32_t sLastSend = 0;

    static void askDescription(uint32_t uid, uint8_t index, void *);
    static L88Desc::Reader sReader(askDescription, nullptr);

    static uint32_t be32(const uint8_t *p)
    {
        return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    }
    static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
    static bool isL88(uint32_t uid) { return (uid >> 16) == L88_UID_HIGH; }

    static uint16_t identifierOf(uint32_t uid) { return sIdentifier != 0 ? sIdentifier : (uint16_t)(uid & 0xFF); }

    /* ------------------------------------------------------------ sending */

    static void push(uint8_t cmd, const uint8_t *data, uint8_t len, bool answerBit = false)
    {
        const uint8_t next = (uint8_t)((sHead + 1) % QUEUE);
        if (next == sTail)
            return; // full: asked again later (timeouts, next search)
        uint8_t *f = sQueue[sHead];
        memset(f, 0, 13);
        const uint16_t hash = Centrale::hash();
        f[1] = (uint8_t)(cmd << 1 | (answerBit ? 1 : 0));
        f[2] = (uint8_t)(hash >> 8);
        f[3] = (uint8_t)hash;
        f[4] = len;
        if (len)
            memcpy(f + 5, data, len);
        sHead = next;
    }

    // Command with the UID of the L88 first, then n bytes
    static void pushUid(uint8_t cmd, uint32_t uid, const uint8_t *rest, uint8_t n, bool answerBit = false)
    {
        uint8_t d[8] = {(uint8_t)(uid >> 24), (uint8_t)(uid >> 16), (uint8_t)(uid >> 8), (uint8_t)uid};
        memcpy(d + 4, rest, n);
        push(cmd, d, (uint8_t)(4 + n), answerBit);
    }

    static void askDescription(uint32_t uid, uint8_t index, void *)
    {
        pushUid(L88Desc::CMD_STATUS_DATA, uid, &index, 1);
    }

    // System 0x0C: identifier of its events, with the response bit, as a CS2
    static void sendIdentifier(uint32_t uid)
    {
        const uint16_t id = identifierOf(uid);
        const uint8_t v[] = {SUB_IDENT, (uint8_t)(id >> 8), (uint8_t)id};
        pushUid(CMD_SYSTEM, uid, v, 3, true);
    }

    static void sendSetting(uint32_t uid, uint8_t channel, uint16_t value)
    {
        const uint8_t v[] = {SUB_CONFIG, channel, (uint8_t)(value >> 8), (uint8_t)value};
        pushUid(CMD_SYSTEM, uid, v, 4);
        sPending[channel] = value;
        sLastChannel = channel;
        sLastValue = value;
        sLastOk = -1;
    }

    static void wakeUp(uint32_t uid)
    {
        static const uint8_t E4[] = {0xE4};
        static const uint8_t X11[] = {0x11};
        pushUid(CMD_BOOTLOADER, uid, E4, 1);
        pushUid(CMD_BOOTLOADER, uid, X11, 1);
        sendIdentifier(uid);
        push(CMD_PING, nullptr, 0); // its answer: present
    }

    /* ------------------------------------------------------------ file */

    static bool save()
    {
        JsonDocument doc;
        doc["version"] = FILE_VERSION;
        doc["identifier"] = sIdentifier;
        JsonObject s = doc["settings"].to<JsonObject>();
        for (uint8_t c = 1; c <= MAX_CHANNEL; c++)
            if (sStoredSet[c])
                s[String(c)] = sStored[c];
        const bool ok = ConfigStore::save(FILE_NAME, doc);
        if (!ok)
            Serial.println("L88: /config/l88.json not written (applied until the next restart)");
        return ok;
    }

    static void store(uint8_t channel, uint16_t value)
    {
        sStoredSet[channel] = true;
        sStored[channel] = value;
    }

    void setup()
    {
        sLock = xSemaphoreCreateMutex();
        JsonDocument doc;
        if (!ConfigStore::load(FILE_NAME, doc))
            return; // nothing kept: the L88 keeps its own settings
        const uint8_t version = doc["version"] | 1;
        if (version < 2)
        {
            // {"bus": [1, 0, 1], "cycleMs": 10}: channels 2-4 and 5-7
            JsonArrayConst bus = doc["bus"];
            for (uint8_t b = 0; b < 3 && b < bus.size(); b++)
                store((uint8_t)(2 + b), (uint16_t)min((int)(bus[b] | 0), 31));
            if (doc["cycleMs"].is<int>())
                for (uint8_t b = 0; b < 3; b++)
                    store((uint8_t)(5 + b), (uint16_t)constrain((int)doc["cycleMs"], 10, 1000));
            save(); // in the new form
        }
        else
        {
            sIdentifier = doc["identifier"] | 0;
            for (JsonPairConst p : doc["settings"].as<JsonObjectConst>())
            {
                const int c = atoi(p.key().c_str());
                if (c >= 1 && c <= MAX_CHANNEL && p.value().is<int>())
                    store((uint8_t)c, (uint16_t)p.value().as<int>());
            }
        }
        Serial.print("L88: settings kept (/config/l88.json):");
        for (uint8_t c = 1; c <= MAX_CHANNEL; c++)
            if (sStoredSet[c])
                Serial.printf(" %u=%u", c, sStored[c]);
        Serial.printf(", identifier %s\n", sIdentifier ? String(sIdentifier).c_str() : "auto");
    }

    /* ------------------------------------------------------------ receiving */

    static void lost()
    {
        Serial.printf("L88 %08lX: lost\n", (unsigned long)sUid);
        sPresent = false;
        sSettled = false;
        sReader.stop();
    }

    static void found(uint32_t uid, const uint8_t *d)
    {
        if (!sPresent)
        {
            if (uid != sUid)
                sDevice = 0;
            sUid = uid;
            sPresent = true;
            sSettled = false;
            sSinceMs = millis();
            Serial.printf("L88 %08lX found (version %u.%u): settings read in %lu s\n", (unsigned long)uid, d[4], d[5],
                          (unsigned long)(SETTLE_MS / 1000));
        }
        sVersion[0] = d[4];
        sVersion[1] = d[5];
        sLastAnswerMs = millis();
    }

    static void rememberContact(uint16_t n, uint8_t s)
    {
        for (uint8_t i = 0; i < sContactCount; i++)
            if (sContacts[i].n == n)
            {
                sContacts[i].s = s;
                return;
            }
        if (sContactCount < MAX_CONTACTS)
            sContacts[sContactCount++] = {n, s};
    }

    void onBusFrame(const uint8_t *f)
    {
        const uint8_t cmd = (uint8_t)(f[1] >> 1);
        const bool answer = f[1] & 1;
        const uint16_t hash = (uint16_t)f[2] << 8 | f[3];
        const uint8_t len = f[4];
        const uint8_t *d = f + 5;
        if (!answer || sLock == nullptr)
            return;
        lock();
        const uint32_t uid = len >= 4 ? be32(d) : 0;
        const uint32_t now = millis();

        if (cmd == L88Desc::CMD_STATUS_DATA)
            sReader.onFrame(hash, len, d, now);
        else if (cmd == CMD_BOOTLOADER && len == 8 && isL88(uid) && (!sPresent || uid == sUid))
        {
            // Sleeping (just switched on, or switched off and on)
            Serial.printf("L88 %08lX in its bootloader: wake-up\n", (unsigned long)uid);
            if (sPresent)
                lost();
            sUid = uid;
            wakeUp(uid);
        }
        else if (cmd == CMD_PING && len == 8 && isL88(uid) && be16(d + 6) == DEVICE_L88 && (!sPresent || uid == sUid))
            found(uid, d);
        else if (cmd == CMD_SYSTEM && len == 7 && sPresent && uid == sUid && d[4] == SUB_CONFIG)
        {
            const uint8_t ch = d[5];
            const bool ok = d[6] != 0;
            if (ch <= MAX_CHANNEL)
            {
                L88Desc::Channel *c = sReader.findChannel(ch);
                if (ok && c != nullptr)
                    c->value = sPending[ch];
                if (ch == sLastChannel)
                    sLastOk = ok ? 1 : 0;
                Serial.printf("L88: setting %u = %u %s\n", ch, sPending[ch], ok ? "accepted" : "REFUSED");
            }
        }
        else if (cmd == CMD_S88_EVENT && len == 8)
        {
            const uint16_t dev = be16(d), n = be16(d + 2), dur = be16(d + 6);
            const uint8_t s = d[5] ? 1 : 0;
            if (sPresent && dev == identifierOf(sUid))
                sDevice = dev;
            rememberContact(n, s);
            sEvents[sEventNext] = {now, n, dur, dev, s};
            sEventNext = (uint8_t)((sEventNext + 1) % MAX_EVENTS);
            if (sEventCount < MAX_EVENTS)
                sEventCount++;
            sEventTotal++;
        }
        unlock();
    }

    /* ------------------------------------------------------------ loop */

    // Descriptions read: the kept settings that differ are sent
    static void applyStored()
    {
        for (uint8_t i = 0; i < sReader.channelCount(); i++)
        {
            const L88Desc::Channel &c = sReader.channel(i);
            if (c.number <= MAX_CHANNEL && sStoredSet[c.number] && sStored[c.number] != c.value &&
                sStored[c.number] >= c.low && sStored[c.number] <= c.high)
                sendSetting(sUid, c.number, sStored[c.number]);
        }
    }

    void loop()
    {
        if (!CanBus::ready() || sLock == nullptr)
            return;
        lock();
        const uint32_t now = millis();

        if (!sPresent)
        {
            if (sLastSearchMs == 0 || now - sLastSearchMs >= SEARCH_MS)
            {
                sLastSearchMs = now | 1;
                push(CMD_BOOTLOADER, nullptr, 0); // a sleeping L88 answers this
                push(CMD_PING, nullptr, 0);       // an awake one this
            }
        }
        else
        {
            if (now - sLastSearchMs >= PRESENCE_MS)
            {
                sLastSearchMs = now | 1;
                push(CMD_PING, nullptr, 0);
            }
            if (now - sLastAnswerMs > LOST_MS)
                lost();
        }

        if (sPresent)
        {
            // Settled: identifier, then the descriptions
            if (!sSettled && now - sSinceMs >= SETTLE_MS)
            {
                sSettled = true;
                sendIdentifier(sUid);
                sReader.start(sUid, now);
            }
            const bool wasDone = sReader.done();
            sReader.poll(now);
            if (sReader.failed())
            {
                if (sFailedMs == 0)
                {
                    sFailedMs = now | 1;
                    Serial.printf("L88: description %u not read, again in %lu s\n", sReader.index(),
                                  (unsigned long)(RETRY_READ_MS / 1000));
                }
                else if (now - sFailedMs >= RETRY_READ_MS)
                {
                    sFailedMs = 0;
                    sReader.start(sUid, now);
                }
            }
            if (sWantReload && sSettled)
            {
                sWantReload = false;
                sReader.start(sUid, now);
            }
            if (sWantIdentifier)
            {
                sWantIdentifier = false;
                sendIdentifier(sUid);
            }
            if (sReader.done() && !wasDone)
            {
                const L88Desc::Info &info = sReader.info();
                Serial.printf("L88 %08lX: %u settings read (article %s, serial %lu)\n", (unsigned long)sUid,
                              sReader.channelCount(), info.article, (unsigned long)info.serial);
                sWantSet = 0; // applyStored() sends every kept value that differs
                applyStored();
            }
            // Settings changed from another task (web page, console)
            const uint32_t want = sWantSet;
            if (want != 0 && sReader.done())
            {
                sWantSet = 0;
                for (uint8_t c = 1; c <= MAX_CHANNEL; c++)
                    if ((want & (1UL << (c - 1))) && sStoredSet[c])
                        sendSetting(sUid, c, sStored[c]);
            }
        }

        if (sTail != sHead && now - sLastSend >= GAP_MS)
        {
            CanBus::send(sQueue[sTail], 13);
            sTail = (uint8_t)((sTail + 1) % QUEUE);
            sLastSend = now;
        }
        unlock();
    }

    /* ------------------------------------------------------------ requests */

    const char *setChannel(uint8_t channel, uint16_t value)
    {
        if (sLock == nullptr || channel == 0 || channel > MAX_CHANNEL)
            return "canal inconnu";
        lock();
        const L88Desc::Channel *c = sReader.done() ? sReader.findChannel(channel) : nullptr;
        if (sReader.done() && c == nullptr)
        {
            unlock();
            return "canal inconnu";
        }
        if (c != nullptr && (value < c->low || value > c->high))
        {
            unlock();
            return "valeur hors limites";
        }
        store(channel, value);
        sWantSet = sWantSet | (1UL << (channel - 1));
        save();
        unlock();
        return nullptr;
    }

    bool setIdentifier(uint16_t identifier)
    {
        if (sLock == nullptr)
            return false;
        lock();
        sIdentifier = identifier;
        sWantIdentifier = true;
        const bool ok = save();
        unlock();
        return ok;
    }

    void reload()
    {
        sWantReload = true;
    }

    bool configure(uint8_t bus1, uint8_t bus2, uint8_t bus3, uint16_t cycleMs)
    {
        if (sLock == nullptr)
            return false;
        lock();
        const uint8_t bus[3] = {bus1, bus2, bus3};
        uint32_t want = 0;
        for (uint8_t b = 0; b < 3; b++)
        {
            store((uint8_t)(2 + b), min(bus[b], (uint8_t)31));
            want |= 1UL << (1 + b);
            if (cycleMs != 0)
            {
                store((uint8_t)(5 + b), constrain(cycleMs, (uint16_t)10, (uint16_t)1000));
                want |= 1UL << (4 + b);
            }
        }
        sWantSet = sWantSet | want;
        const bool ok = save();
        unlock();
        return ok;
    }

    /* ------------------------------------------------------------ state */

    static const char *stateName()
    {
        if (!sPresent)
            return "absent";
        if (!sSettled)
            return "settling";
        if (sReader.done())
            return "ready";
        return sReader.failed() ? "failed" : "reading";
    }

    void printStatus()
    {
        if (sLock == nullptr)
            return;
        lock();
        Serial.printf("\nL88: %s", stateName());
        if (sUid != 0)
            Serial.printf(", UID %08lX, version %u.%u, identifier %u%s", (unsigned long)sUid, sVersion[0], sVersion[1],
                          identifierOf(sUid), sIdentifier ? "" : " (auto)");
        Serial.printf(", %lu S88 events\n", (unsigned long)sEventTotal);
        for (uint8_t i = 0; i < sReader.channelCount(); i++)
        {
            const L88Desc::Channel &c = sReader.channel(i);
            Serial.printf("  %2u: %u (%u..%u) %s%s%s", c.number, c.value, c.low, c.high, c.label, c.unit[0] ? ", " : "",
                          c.unit);
            if (c.type == 1 && c.value < L88Desc::MAX_CHOICES)
                Serial.printf(" = %s", c.choice[c.value]);
            if (c.number <= MAX_CHANNEL && sStoredSet[c.number])
                Serial.printf("  [kept %u]", sStored[c.number]);
            Serial.println();
        }
        unlock();
    }

    void status(JsonObject out)
    {
        if (sLock == nullptr)
            return;
        lock();
        const uint32_t now = millis();
        out["present"] = sPresent;
        out["state"] = stateName();
        char uid[9];
        snprintf(uid, sizeof(uid), "%08lX", (unsigned long)sUid);
        out["uid"] = sUid ? uid : "";
        out["version"] = String(sVersion[0]) + "." + String(sVersion[1]);
        out["identifier"] = sIdentifier;
        out["device"] = sUid ? identifierOf(sUid) : 0;
        out["deviceSeen"] = sDevice;
        out["progress"] = sReader.index();
        out["total"] = sReader.descriptions();
        const L88Desc::Info &info = sReader.info();
        out["article"] = info.article;
        out["serial"] = info.serial;
        out["name"] = info.name;
        out["events"] = sEventTotal;
        JsonArray chs = out["channels"].to<JsonArray>();
        if (sReader.done())
            for (uint8_t i = 0; i < sReader.channelCount(); i++)
            {
                const L88Desc::Channel &c = sReader.channel(i);
                JsonObject o = chs.add<JsonObject>();
                o["n"] = c.number;
                o["type"] = c.type;
                o["label"] = c.label;
                o["unit"] = c.unit;
                o["low"] = c.low;
                o["high"] = c.high;
                o["value"] = c.value;
                if (c.type == 1)
                {
                    JsonArray ch = o["choices"].to<JsonArray>();
                    for (uint8_t k = 0; k < c.choices; k++)
                        ch.add(c.choice[k]);
                }
                if (c.number <= MAX_CHANNEL && sStoredSet[c.number])
                    o["stored"] = sStored[c.number];
            }
        JsonArray cs = out["contacts"].to<JsonArray>();
        for (uint8_t i = 0; i < sContactCount; i++)
        {
            JsonObject o = cs.add<JsonObject>();
            o["n"] = sContacts[i].n;
            o["s"] = sContacts[i].s;
        }
        JsonArray ev = out["log"].to<JsonArray>();
        for (uint8_t k = 0; k < sEventCount; k++)
        {
            const Event &e = sEvents[(sEventNext + MAX_EVENTS - 1 - k) % MAX_EVENTS]; // newest first
            JsonObject o = ev.add<JsonObject>();
            o["ago"] = (now - e.ms) / 1000;
            o["n"] = e.n;
            o["s"] = e.s;
            o["d"] = e.d;
            o["dev"] = e.dev;
        }
        if (sLastChannel >= 0)
        {
            JsonObject l = out["last"].to<JsonObject>();
            l["n"] = sLastChannel;
            l["v"] = sLastValue;
            l["ok"] = sLastOk;
        }
        unlock();
    }
}
