/*

   WebUi.h

   Settings of the command station from a web browser: http://<IP>/ (port
   80, the same WiFi as Rocrail, or the access point of the command station,
   http://192.168.4.1/, see WifiSetup.h). The page is written in web/
   (index.html, style.css, app.js) and put in the program, gzipped, at each
   build (tools/embed_web.py writes src/WebAssets.h): one upload, the page
   always matches the program, and LittleFS keeps only the settings. The
   settings go through a small JSON API and are saved in LittleFS
   (ConfigStore.h), one file per subject.

     GET  /                  page (web/index.html), and the other files of web/
     GET  /api/l88           Link S88: state, settings read in the L88
                             (descriptions), contacts, last events
     POST /api/l88           {"channel": n, "value": v}: a setting, kept;
                             {"identifier": n}; {"reload": true};
                             {"bus": [1, 0, 1], "cycleMs": 10}: as the console K
     GET  /api/centrale      UID of the command station, CAN hash
     POST /api/centrale      {"uid": "MAC"} or {"uid": "47A1B2C3"}: new UID, restart
     GET  /api/network       WiFi: state, access point, settings (no password)
     POST /api/network       {"ssid", "password", "dhcp", "ip", "gateway",
                             "subnet", "hostname", "apPassword"}: stored, restart
     GET  /api/scan          WiFi networks around
     GET  /api/files         files of /config, space used
     GET  /api/config?name=  raw content of /config/<name>.json (backup;
                             network.json without the passwords)

   The web page and the serial console call the same functions (here
   LinkS88::configure, LinkS88::setChannel): one place for each setting.

   The server runs in its own task, of low priority, on core 0: the track
   signal (RMT, core 1) and the feedback are not slowed down.

   Next subjects, on the same model: RailCom, protection and current,
   locomotives, mfx.

*/

#pragma once

namespace WebUi
{
    // After WifiSetup::setup() and ConfigStore::setup()
    void setup();
}
