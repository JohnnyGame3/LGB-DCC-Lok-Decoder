#ifndef CV_H
#define CV_H

#include <Arduino.h>

// CV-Nummern
enum CvNummer : uint16_t
{
    CV_ADRESSE_KURZ     = 1,    // Kurze Adresse 1..127
    CV_VSTART           = 2,    // Anfahrspannung 0..255 (255 = 100 % PWM)
    CV_BESCHLEUNIGUNG   = 3,    // Anfahrverzögerung, 1 Einheit ~ 0,9 s von Stillstand bis Vollgas (0 = sofort)
    CV_BREMSZEIT        = 4,    // Bremsverzögerung, gleiche Einheit
    CV_VHIGH            = 5,    // Höchstgeschwindigkeit 0..255
    CV_VMID             = 6,    // Mittengeschwindigkeit 0..255 (0 = automatisch linear)
    CV_PWM_FREQUENZ     = 9,    // Motor-PWM in 100 Hz: 200 = 20 kHz (Standard), Änderung wirkt nach Neustart
    CV_VERSION          = 7,    // Decoder-Version (nur lesen)
    CV_HERSTELLER       = 8,    // Hersteller-ID (lesen); 8 schreiben = Werkseinstellung
    CV_TIMEOUT          = 11,   // Signalverlust: nach n Sekunden anhalten (0 = nie)
    CV_ADRESSE_LANG_H   = 17,   // Lange Adresse, oberes Byte (192..231)
    CV_ADRESSE_LANG_L   = 18,   // Lange Adresse, unteres Byte
    CV_KONFIG           = 29,   // Konfiguration (Bits siehe unten)

    CV_SERVO1_AUS       = 50,   // Servo 1 Position bei F2 = aus, Pulsbreite in 10 µs (100 = 1,0 ms)
    CV_SERVO1_AN        = 51,   // Servo 1 Position bei F2 = an
    CV_SERVO2_AUS       = 52,   // Servo 2 Position bei F3 = aus
    CV_SERVO2_AN        = 53,   // Servo 2 Position bei F3 = an
    CV_SERVO_SPEED      = 54,   // Servo-Tempo in µs pro 20 ms (0 = sofort)
    CV_SERVO_ABSCHALTEN = 55,   // Servo-Signal nach n * 0,1 s Stillstand abschalten (0 = nie)
    CV_FUNK             = 60,   // Funk: 0 = aus, 1 = zusätzlich zum DCC-Gleis, 2 = auch ohne DCC
    CV_FUNK_KANAL       = 61,   // WLAN-Kanal 1..13 (wirkt nach Neustart)
    CV_AUSGANG          = 70,   // CV70..CV79: welche Funktion schaltet welchen Ausgang (siehe Defines.h)
    CV_FUNK_JETZT       = 98,   // nur schreiben, Wert = WLAN-Kanal 1..13: Funk 10 Minuten lang einschalten (wird nicht gespeichert)
    CV_UPDATE           = 99    // 42 schreiben = Firmware-Update per WLAN starten
};

// Bits in CV29
const uint8_t CV29_RICHTUNG_UMKEHR = 0x01; // Bit 0: Fahrtrichtung umkehren
const uint8_t CV29_28_STUFEN       = 0x02; // Bit 1: 1 = 28 Stufen, 0 = 14 Stufen (126 Stufen werden immer automatisch erkannt)
const uint8_t CV29_ANALOG          = 0x04; // Bit 2: Analogbetrieb erlaubt
const uint8_t CV29_LANGE_ADRESSE   = 0x20; // Bit 5: lange Adresse (CV17/18) benutzen

void    CVSetup();                              // CVs aus dem Flash laden
bool    CVGueltig(uint16_t cv);                 // gibt es diese CV?
uint16_t CVNummer(int index);                   // index-te CV der Tabelle, 0 = Ende
uint8_t FunkAnforderung();                      // CV98 geschrieben: Kanal (einmalig), sonst 0
uint8_t CVLesen(uint16_t cv);                   // 0, wenn es die CV nicht gibt
bool    CVSchreiben(uint16_t cv, uint8_t wert); // false = unbekannt / Wert außerhalb des Bereichs
void    UpdateAnfordern();                      // Update-Modus beim nächsten Start + Neustart verlangen
bool    NeustartAngefordert();                  // wurde ein Neustart (z.B. für das Update) verlangt?
void    CVWerkseinstellung();                   // alle CVs auf Standard

// Kleiner Speicher für sonstige Zustände (z.B. Servo-Position), bleibt nach Stromausfall erhalten
uint8_t SpeicherLesen(const char* schluessel, uint8_t standard);
void    SpeicherSchreiben(const char* schluessel, uint8_t wert);
size_t  SpeicherBlobSchreiben(const char* schluessel, const void* daten, size_t laenge);
size_t  SpeicherBlobLesen(const char* schluessel, void* puffer, size_t maxLaenge);  // 0 = nicht vorhanden
void    SpeicherLoeschen(const char* schluessel);

#endif // CV_H
