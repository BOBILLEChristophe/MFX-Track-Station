/*

   WifiSetup.cpp

   See WifiSetup.h.

*/

#include "WifiSetup.h"
#include "ConfigStore.h"
#include "Centrale.h"
#include <WiFi.h>
#include <ESPmDNS.h>

// First start only, without /config/network.json: the network of
// src/secrets.h, if it exists (ignored by Git)
#if __has_include("secrets.h")
#include "secrets.h"
#define HAVE_SECRETS 1
#endif

namespace WifiSetup
{
    static const char *FILE_NAME = "network"; // /config/network.json
    static const uint8_t FILE_VERSION = 1;
    static const uint32_t CONNECT_MS = 15000;    // first connection, and each retry
    static const uint32_t LOST_MS = 30000;       // WiFi lost for so long: access point
    static const uint32_t RETRY_MS = 120000;     // access point open: retry of the WiFi
    static const char *DEFAULT_HOSTNAME = "mfx-track-station";
    static const char *DEFAULT_AP_PASSWORD = "mfxtrack";

    struct Settings
    {
        String ssid;
        String password;
        bool dhcp = false;
        IPAddress ip = IPAddress(192, 168, 1, 210);
        IPAddress gateway = IPAddress(192, 168, 1, 1);
        IPAddress subnet = IPAddress(255, 255, 255, 0);
        String hostname = DEFAULT_HOSTNAME;
        String apPassword = DEFAULT_AP_PASSWORD;
    };

    static Settings sSet;                  // in use (read by the watch task)
    static SemaphoreHandle_t sMutex = nullptr;
    static SemaphoreHandle_t sScanMutex = nullptr; // one scan at a time (web page / watch task)
    static bool sFromFile = false;         // false: secrets.h or nothing
    static volatile bool sApOn = false;
    static String sApName;
    static uint32_t sLostSince = 0;        // WiFi lost since (ms), 0: connected
    static uint32_t sLastTry = 0;          // last retry while the access point is open
    static uint32_t sTryStart = 0;         // retry in progress since (ms), 0: none

    static void lock() { xSemaphoreTake(sMutex, portMAX_DELAY); }

    // Is this network in range? Short scan (about 2 s): the clients of the
    // access point lose it for this time only, unlike a connection attempt
    // that keeps hopping from channel to channel.
    static bool visible(const String &ssid)
    {
        xSemaphoreTake(sScanMutex, portMAX_DELAY);
        const int n = WiFi.scanNetworks(false, false);
        bool found = false;
        for (int i = 0; i < n && !found; i++)
            found = WiFi.SSID(i) == ssid;
        WiFi.scanDelete();
        xSemaphoreGive(sScanMutex);
        return found;
    }
    static void unlock() { xSemaphoreGive(sMutex); }

    static bool validHostname(const String &h)
    {
        if (h.length() < 1 || h.length() > 32 || h[0] == '-' || h[h.length() - 1] == '-')
            return false;
        for (size_t i = 0; i < h.length(); i++)
        {
            const char c = h[i];
            if (!(isalnum((unsigned char)c) || c == '-'))
                return false;
        }
        return true;
    }

    // A WPA2 password: 8 to 63 characters
    static bool validPassword(const String &p)
    {
        return p.length() >= 8 && p.length() <= 63;
    }

    static void load()
    {
        JsonDocument doc;
        if (ConfigStore::load(FILE_NAME, doc))
        {
            sFromFile = true;
            sSet.ssid = doc["ssid"] | "";
            sSet.password = doc["password"] | "";
            sSet.dhcp = doc["dhcp"] | false;
            IPAddress a;
            if (a.fromString(doc["ip"] | "")) sSet.ip = a;
            if (a.fromString(doc["gateway"] | "")) sSet.gateway = a;
            if (a.fromString(doc["subnet"] | "")) sSet.subnet = a;
            const String h = doc["hostname"] | DEFAULT_HOSTNAME;
            sSet.hostname = validHostname(h) ? h : String(DEFAULT_HOSTNAME);
            const String ap = doc["apPassword"] | DEFAULT_AP_PASSWORD;
            sSet.apPassword = validPassword(ap) ? ap : String(DEFAULT_AP_PASSWORD);
            return;
        }
#ifdef HAVE_SECRETS
        // The example left as it is ("**********"): no network
        if (strchr(ssid, '*') == nullptr)
        {
            sSet.ssid = ssid;
            sSet.password = password;
        }
#endif
    }

    static void applyAddress()
    {
        if (sSet.dhcp)
            WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
        else
            WiFi.config(sSet.ip, sSet.gateway, sSet.subnet, sSet.gateway);
    }

    static void startAp()
    {
        if (sApOn)
            return;
        // A station that keeps trying hops from channel to channel, and the
        // access point with it: its clients lose it. Retries every 2 min.
        WiFi.disconnect(false, false);
        WiFi.mode(WIFI_AP_STA);
        const bool secured = validPassword(sSet.apPassword);
        WiFi.softAP(sApName.c_str(), secured ? sSet.apPassword.c_str() : nullptr);
        sApOn = true;
        sLastTry = millis();
        sTryStart = 0;
        Serial.printf("WiFi: access point \"%s\" open (%s), http://%s/\n", sApName.c_str(),
                      secured ? "WPA2" : "open", WiFi.softAPIP().toString().c_str());
    }

    static void stopAp()
    {
        if (!sApOn)
            return;
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        sApOn = false;
        Serial.println("WiFi: access point closed");
    }

    static void beginStation()
    {
        lock();
        const String s = sSet.ssid, p = sSet.password;
        unlock();
        applyAddress();
        WiFi.begin(s.c_str(), p.length() ? p.c_str() : nullptr);
    }

    static void printConnected()
    {
        Serial.printf("WiFi: connected to \"%s\", address %s (%s), signal %d dBm, http://%s.local/\n",
                      WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), sSet.dhcp ? "DHCP" : "fixed",
                      WiFi.RSSI(), sSet.hostname.c_str());
    }

    // Every second, core 0, low priority
    static void watchTask(void *)
    {
        bool wasConnected = WiFi.status() == WL_CONNECTED;
        for (;;)
        {
            vTaskDelay(pdMS_TO_TICKS(1000));
            const uint32_t now = millis();
            const bool connected = WiFi.status() == WL_CONNECTED;
            if (connected && !wasConnected)
                printConnected();
            if (!connected && wasConnected)
                Serial.println("WiFi: connection lost");
            wasConnected = connected;

            if (!sApOn)
            {
                // Without the access point, the core reconnects by itself
                if (connected)
                    sLostSince = 0;
                else if (sLostSince == 0)
                    sLostSince = now;
                else if (now - sLostSince > LOST_MS)
                    startAp();
                continue;
            }

            const bool someone = WiFi.softAPgetStationNum() > 0;
            if (connected)
            {
                // Network of the house back: the access point closes, even
                // with a client (a computer or phone that joined it by
                // itself goes back to the house network, where the page is
                // at http://<name>.local/)
                sTryStart = 0;
                stopAp();
                sLostSince = 0;
                continue;
            }
            if (sTryStart != 0 && now - sTryStart > CONNECT_MS)
            {
                WiFi.disconnect(false, false); // stop trying until the next retry
                sTryStart = 0;
            }
            // Retry every RETRY_MS. With a client on the access point, only
            // if a short scan sees the network: a blind attempt would cut
            // the client for 15 s each time, and a computer that joined the
            // access point by itself would block the retries for ever.
            lock();
            const String target = sSet.ssid;
            unlock();
            if (sTryStart == 0 && target.length() && now - sLastTry > RETRY_MS)
            {
                sLastTry = now;
                if (someone && !visible(target))
                    continue;
                sTryStart = millis();
                Serial.printf("WiFi: trying \"%s\" again%s\n", target.c_str(),
                              someone ? " (seen by a scan)" : "");
                beginStation();
            }
        }
    }

    void setup()
    {
        sMutex = xSemaphoreCreateMutex();
        sScanMutex = xSemaphoreCreateMutex();
        load();
        char name[32];
        snprintf(name, sizeof(name), "MFX-Track-Station-%04X", (unsigned)(Centrale::gUid() & 0xFFFF));
        sApName = name;

        // The settings are ours (/config/network.json): the core must not
        // write them to its NVS at each start
        WiFi.persistent(false);
        WiFi.setHostname(sSet.hostname.c_str());
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);

        if (sSet.ssid.length() == 0)
        {
            Serial.println("WiFi: no network set");
            startAp();
        }
        else
        {
            Serial.printf("WiFi: connecting to \"%s\"%s", sSet.ssid.c_str(),
                          sFromFile ? "" : " (src/secrets.h)");
            beginStation();
            const uint32_t t0 = millis();
            while (WiFi.status() != WL_CONNECTED && millis() - t0 < CONNECT_MS)
            {
                delay(500);
                Serial.print(".");
            }
            Serial.println();
            if (WiFi.status() == WL_CONNECTED)
                printConnected();
            else
            {
                Serial.printf("WiFi: \"%s\" not reached in %lu s\n", sSet.ssid.c_str(),
                              (unsigned long)(CONNECT_MS / 1000));
                startAp();
            }
        }

        if (MDNS.begin(sSet.hostname.c_str()))
            MDNS.addService("http", "tcp", 80);

        xTaskCreatePinnedToCore(watchTask, "WiFiWatch", 3 * 1024, NULL, 1, NULL, 0);
    }

    void status(JsonObject out)
    {
        const bool connected = WiFi.status() == WL_CONNECTED;
        out["connected"] = connected;
        if (connected)
        {
            out["ssidNow"] = WiFi.SSID();
            out["ipNow"] = WiFi.localIP().toString();
            out["rssi"] = WiFi.RSSI();
        }
        JsonObject ap = out["ap"].to<JsonObject>();
        ap["on"] = (bool)sApOn;
        ap["name"] = sApName;
        if (sApOn)
        {
            ap["ip"] = WiFi.softAPIP().toString();
            ap["clients"] = WiFi.softAPgetStationNum();
        }
        out["mac"] = WiFi.macAddress();

        lock();
        JsonObject s = out["settings"].to<JsonObject>();
        s["ssid"] = sSet.ssid;
        s["passwordSet"] = sSet.password.length() > 0;
        s["dhcp"] = sSet.dhcp;
        s["ip"] = sSet.ip.toString();
        s["gateway"] = sSet.gateway.toString();
        s["subnet"] = sSet.subnet.toString();
        s["hostname"] = sSet.hostname;
        s["apPasswordDefault"] = sSet.apPassword == DEFAULT_AP_PASSWORD;
        s["fromFile"] = sFromFile;
        unlock();
    }

    const char *configure(JsonObjectConst in)
    {
        lock();
        Settings n = sSet;
        unlock();

        const char *ssidIn = in["ssid"] | "";
        n.ssid = ssidIn;
        n.ssid.trim();
        if (n.ssid.length() < 1 || n.ssid.length() > 32)
            return "nom du réseau (SSID) : 1 à 32 caractères";

        const String pass = in["password"] | "";
        if (pass.length())
        {
            if (!validPassword(pass))
                return "mot de passe du WiFi : 8 à 63 caractères";
            n.password = pass;
        }

        n.dhcp = in["dhcp"] | n.dhcp;
        if (!n.dhcp)
        {
            IPAddress ip, gw, mask;
            if (!ip.fromString(in["ip"] | "") || !gw.fromString(in["gateway"] | "") ||
                !mask.fromString(in["subnet"] | ""))
                return "adresse, passerelle ou masque non valides (ex. 192.168.1.210)";
            n.ip = ip;
            n.gateway = gw;
            n.subnet = mask;
        }

        String host = in["hostname"] | "";
        host.trim();
        if (host.length() == 0)
            host = n.hostname;
        host.toLowerCase();
        if (!validHostname(host))
            return "nom sur le réseau : 1 à 32 lettres, chiffres ou tirets";
        n.hostname = host;

        const String ap = in["apPassword"] | "";
        if (ap.length())
        {
            if (!validPassword(ap))
                return "mot de passe du point d'accès : 8 à 63 caractères";
            n.apPassword = ap;
        }

        JsonDocument doc;
        doc["version"] = FILE_VERSION;
        doc["ssid"] = n.ssid;
        doc["password"] = n.password;
        doc["dhcp"] = n.dhcp;
        doc["ip"] = n.ip.toString();
        doc["gateway"] = n.gateway.toString();
        doc["subnet"] = n.subnet.toString();
        doc["hostname"] = n.hostname;
        doc["apPassword"] = n.apPassword;
        if (!ConfigStore::save(FILE_NAME, doc))
            return "réglages non enregistrés (LittleFS)";

        lock();
        sSet = n;
        sFromFile = true;
        unlock();
        Serial.printf("WiFi: settings stored (\"%s\", %s), used after the restart\n", n.ssid.c_str(),
                      n.dhcp ? "DHCP" : n.ip.toString().c_str());
        return nullptr;
    }

    void scan(JsonArray out)
    {
        xSemaphoreTake(sScanMutex, portMAX_DELAY);
        const int n = WiFi.scanNetworks(false, false);
        for (int i = 0; i < n; i++)
        {
            const String s = WiFi.SSID(i);
            if (s.length() == 0)
                continue; // hidden network
            bool seen = false;
            for (JsonObject o : out)
                if (s == o["ssid"].as<const char *>())
                {
                    seen = true; // the same network on several access points: the best one
                    if (WiFi.RSSI(i) > o["rssi"].as<int>())
                        o["rssi"] = WiFi.RSSI(i);
                    break;
                }
            if (seen)
                continue;
            JsonObject o = out.add<JsonObject>();
            o["ssid"] = s;
            o["rssi"] = WiFi.RSSI(i);
            o["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
        }
        WiFi.scanDelete();
        xSemaphoreGive(sScanMutex);
    }

    String publicJson()
    {
        JsonDocument doc;
        if (!ConfigStore::load(FILE_NAME, doc))
            return String();
        doc["passwordSet"] = (doc["password"] | "")[0] != 0;
        doc.remove("password");
        doc.remove("apPassword");
        String out;
        serializeJsonPretty(doc, out);
        return out;
    }

    void printStatus()
    {
        if (WiFi.status() == WL_CONNECTED)
            printConnected();
        else
            Serial.printf("WiFi: not connected%s\n", sSet.ssid.length() ? "" : " (no network set)");
        if (sApOn)
            Serial.printf("WiFi: access point \"%s\" open, http://%s/, %u client(s)\n", sApName.c_str(),
                          WiFi.softAPIP().toString().c_str(), WiFi.softAPgetStationNum());
    }

    String address()
    {
        if (WiFi.status() == WL_CONNECTED)
            return WiFi.localIP().toString();
        return sApOn ? WiFi.softAPIP().toString() : String("0.0.0.0");
    }

    String hostname()
    {
        lock();
        const String h = sSet.hostname;
        unlock();
        return h;
    }
}
