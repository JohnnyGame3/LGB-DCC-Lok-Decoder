#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <ArduinoOTA.h>
#include "OTA.h"
#include "Defines.h"

// WLAN-Name, Passwort und OTA_WLAN_OFFEN stehen in Defines.h
static const unsigned long OTA_TIMEOUT_MS = 10UL * 60UL * 1000UL; // so lange wartet der Update-Modus

static WebServer server(80);
static unsigned long aktivMs = 0;      // letzte Aktivität (verlängert die Wartezeit während eines Uploads)
static bool apOk = false;
static bool fertig = false;
static bool fehler = false;

static const char SEITE[] =
    "<!DOCTYPE html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'><title>Lok-Update</title></head>"
    "<body style='font-family:sans-serif;max-width:30em;margin:2em auto'>"
    "<h2>Firmware-Update</h2>"
    "<p>Datei <b>firmware.bin</b> auswählen und hochladen. Die Lok startet danach neu.</p>"
    "<form method='POST' action='/update' enctype='multipart/form-data'>"
    "<input type='file' name='firmware' accept='.bin'><br><br>"
    "<input type='submit' value='Hochladen'></form></body></html>";

// Bei offenem WLAN muss der Browser sich mit Benutzer "lok" und dem OTA-Passwort anmelden
static bool Berechtigt()
{
#if OTA_WLAN_OFFEN
    return OTA_PASSWORT[0] == 0 || server.authenticate("lok", OTA_PASSWORT);   // leeres Passwort = keine Abfrage
#else
    return true;
#endif
}

static void Hochladen()
{
    if (!Berechtigt()) return;
    HTTPUpload& up = server.upload();
    aktivMs = millis();
    if (up.status == UPLOAD_FILE_START)
    {
        fehler = !Update.begin(UPDATE_SIZE_UNKNOWN);
    }
    else if (up.status == UPLOAD_FILE_WRITE)
    {
        if (!fehler && Update.write(up.buf, up.currentSize) != up.currentSize) fehler = true;
    }
    else if (up.status == UPLOAD_FILE_END)
    {
        if (!fehler && !Update.end(true)) fehler = true;
    }
    else if (up.status == UPLOAD_FILE_ABORTED)
    {
        Update.abort();
        fehler = true;
    }
}

static void Fertig()
{
    if (!Berechtigt()) { server.requestAuthentication(); return; }
    server.sendHeader("Connection", "close");
    server.send(fehler ? 500 : 200, "text/plain",
                fehler ? "FEHLER - das alte Programm bleibt aktiv, die Lok startet neu."
                       : "OK - die Lok startet neu.");
    fertig = true;
}

static void Startseite()
{
    if (!Berechtigt()) { server.requestAuthentication(); return; }
    server.send(200, "text/html", SEITE);
}

void OtaModus()
{
    detachInterrupt(DCC_PIN);               // DCC wird hier nicht gebraucht
    WiFi.mode(WIFI_AP);
#if OTA_WLAN_OFFEN
    apOk = WiFi.softAP(OTA_SSID, nullptr, 1, 0, 2);
#else
    apOk = WiFi.softAP(OTA_SSID, OTA_PASSWORT, 1, 0, 2);   // Kanal 1, sichtbar, höchstens 2 Geräte
#endif
    // Geringere Sendeleistung = kleinere Stromspitzen. Bei schwacher Versorgung scheitert sonst die Anmeldung
    // (sieht dann aus wie "falsches Passwort"). Handy/PC sind ohnehin nur wenige Meter entfernt.
    WiFi.setTxPower(WIFI_POWER_8_5dBm);

    server.on("/", HTTP_GET, Startseite);
    server.on("/update", HTTP_POST, Fertig, Hochladen);
    server.begin();

    // Zusätzlich ArduinoOTA: damit lädt auch VS Code / PlatformIO direkt hoch (upload_protocol = espota)
    ArduinoOTA.setHostname("lok-update");
    if (OTA_PASSWORT[0] != 0) ArduinoOTA.setPassword(OTA_PASSWORT);            // leeres Passwort = Upload ohne --auth
    ArduinoOTA.onStart([]() { aktivMs = millis(); });
    ArduinoOTA.onProgress([](unsigned int, unsigned int) { aktivMs = millis(); });
    ArduinoOTA.begin();

    aktivMs = millis();
    while (millis() - aktivMs < OTA_TIMEOUT_MS)
    {
        server.handleClient();
        ArduinoOTA.handle();
        if (fertig) { delay(500); break; }
        // blinkendes Licht = Update-Modus; schnelles Blinken = WLAN konnte nicht gestartet werden
        digitalWrite(LZ, ((millis() / (apOk ? 500 : 100)) & 1) ? HIGH : LOW);
        delay(2);
    }
    ESP.restart();
}
