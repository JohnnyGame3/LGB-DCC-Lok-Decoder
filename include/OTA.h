#ifndef OTA_H
#define OTA_H

// Firmware-Update per WLAN. Wird mit CV99 = 42 angefordert, der Decoder startet dann neu und öffnet das WLAN
// "Lok-Update" (Passwort siehe OTA.cpp). Im Browser http://192.168.4.1 öffnen und firmware.bin hochladen.
// Hochladen geht im Browser oder direkt aus VS Code / PlatformIO (upload_protocol = espota, upload_port = 192.168.4.1).
// Das Licht LZ blinkt, solange der Update-Modus aktiv ist. Nach 10 Minuten ohne Update startet die Lok normal.
void OtaModus();

#endif // OTA_H

