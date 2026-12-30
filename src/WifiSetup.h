/*

   WifiSetup.h

   WiFi of the command station, with a fallback access point.

   Settings in /config/network.json (ConfigStore.h): SSID, password, DHCP
   or fixed address (address, gateway, mask), name on the network, password
   of the access point. On the first start, without this file, the values
   of src/secrets.h (if it exists) and the fixed address 192.168.1.210, as
   before.

   Start: connection to the WiFi of the house (15 s at most). Without it, the
   command station opens its own access point "MFX-Track-Station-XXXX"
   (XXXX: end of its UID), address 192.168.4.1, WPA2 password "mfxtrack"
   by default: a phone or a computer connects to it and opens
   http://192.168.4.1/ to enter the network (section "Réseau WiFi").
   Meanwhile the command station tries the WiFi of the house again every
   2 minutes; once connected, the access point closes. While a client is
   on the access point, the retry happens only if a short scan (about 2 s)
   sees the network: a computer that joined the access point by itself
   (it knows it from an earlier visit) does not block the return to the
   house network any more.
   The same if the WiFi of the house is lost for 30 s while running.

   Name on the network (mDNS): http://mfx-track-station.local/ by default.

   Rocrail (port 15731) and the web page are served on both: the WiFi of
   the house and the access point.

   The password of the WiFi is never sent back by the web page, nor by the
   download of the configuration files: it stays in the flash of the board.

*/

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

namespace WifiSetup
{
    // After ConfigStore::setup(): connects, or opens the access point
    // (waits 15 s at most), then a task watches the connection.
    void setup();

    // State for the web page and the console: mode, SSID, address, signal,
    // access point, settings (without the passwords)
    void status(JsonObject out);

    // New settings from the web page: {"ssid", "password" (empty: kept),
    // "dhcp", "ip", "gateway", "subnet", "hostname", "apPassword" (empty:
    // kept)}. Checked, stored in /config/network.json. The command station
    // must restart to use them. Returns an error message, or nullptr.
    const char *configure(JsonObjectConst in);

    // Networks seen around (scan of about 2 s): [{"ssid", "rssi", "open"}]
    void scan(JsonArray out);

    // /config/network.json without the passwords (download of the files)
    String publicJson();

    // Console: state on one line
    void printStatus();

    // Address of the page now: on the house network, else of the access point
    String address();
    // Name on the network (http://<name>.local/)
    String hostname();
}
