/*
Entwickelt Anfang 2025, überarbeitet Dezember 2026
Für G-Scale Modelle

Lok-Übersicht (Werte sind jetzt nur noch STANDARDWERTE, zur Laufzeit gelten die CVs):
    AEG E.2:     Adresse 2,  F1 = Steckdose Hinten, F2 = Steckdose Vorne, Vstart 56 %, SERVOS=false, ANALOG_INVERTIERT=true
    Schöma:      Adresse 61, F1 = Steckdose Hinten,                       Vstart 55 %, SERVOS=false
    Stainz 4:    Adresse 4,                                               Vstart 54 %
    Diesellok V51: Adresse 51, F1 = Sound (extern), F2/F3 = Steckdosen,   Vstart 60 %
    Krokodil:    Adresse 13, F1 = Sound (extern), F2/F3 = Steckdosen,     Vstart 60 %
    Diesellok D10: Adresse 10, F1 = Zusatzleuchte, F2 = Servo Hinten, F3 = Servo Vorne, Vstart 56 %, SERVOS=true
*/
#ifndef DEFINES_H
#define DEFINES_H

#include <Arduino.h>

// ======================== Standardwerte pro Lok (werden zu CV-Standardwerten) ========================
const int  LOK_ADRESSE       = 10;     // Standard für CV1
const int  MIN_PROZENT       = 56;     // Standard für CV2 (Anfahrspannung in % PWM)
const bool SERVOS            = true;  // true = GP9/GP10 steuern Servos (F2/F3), false = normale Ausgänge
const bool ANALOG_INVERTIERT = false;  // false = bisheriges "if(!=)", true = "if(==)" (AEG E.2)

const uint8_t DECODER_VERSION    = 11;  // CV7  (1.1)
const uint8_t DECODER_HERSTELLER = 13;  // CV8  (13 = Selbstbau / "public domain" bei der NMRA)

// ======================== Firmware-Update per WLAN (CV99 = 42) ========================
// Das WLAN ist nur im Update-Modus an. Passwort mindestens 8 Zeichen.
// Beim Upload aus VS Code muss das Passwort auch in der platformio.ini stehen (upload_flags = --auth=...).
#define OTA_WLAN_OFFEN 1                          // 1 = WLAN ohne Passwort (Upload bleibt per Passwort geschützt), 0 = WLAN mit Passwort (WPA2)
#define OTA_PER_F28    1                          // 1 = Update-Modus auch per Funktionstaste F28 (Lok steht, F28 an, 2 s halten)
const char* const OTA_SSID     = "Lok-Update";    // Name des WLANs
const char* const OTA_PASSWORT = "dccupdate";     // Passwort. Bei OTA_WLAN_OFFEN 1: Passwort für Upload-Seite (Benutzer "lok") und VS Code;
                                                  // leer lassen ("") = komplett offen, in VS Code ist dann kein --auth nötig

// ======================== Einstellungen beim Aufspielen ========================
// Die CVs stehen im Flash und bleiben beim Aufspielen einer neuen Version erhalten. Adresse und Vstart aus dieser Datei
// gelten daher nur beim allerersten Start. 1 = beim nächsten Aufspielen (nach jeder Änderung dieser Datei) werden die CVs
// einmalig auf die Werte aus dieser Datei zurückgesetzt. Danach wieder auf 0 stellen, sonst gehen später per CV
// eingestellte Werte bei jeder Änderung dieser Datei verloren.
#define CV_NEU_AUS_DEFINES 0

// ======================== Pinout ========================
//                             // Standard // Funktion
const int DCC_PIN = 11;        // 11       // DCC Signal Pin   INPUT
const int IN1_PIN = 12;        // 12       // H-Brücke (Motor 1) Rechtslauf
const int IN2_PIN = 13;        // 13       // H-Brücke (Motor 1) Linkslauf

const int LV = 5;              // Licht vorne
const int LH = 6;              // Licht hinten
const int LZ = 7;              // Licht Zusatz

const int ZF1 = 3;             // Zusatzfunktion 1
const int ZF2 = 4;             // Zusatzfunktion 2
const int ZF3 = 1;             // Zusatzfunktion 3
const int ZF4 = 2;             // Zusatzfunktion 4

const int GP8  = 8;            // Pin 8  Zusatz
const int GP9  = 9;            // Pin 9  Zusatz   SERVO 1
const int GP10 = 10;           // Pin 10 Zusatz   SERVO 2

// ======================== Ausgänge: welche Funktion schaltet was? (CV70..CV79) ========================
// Wert = Funktionsnummer 0..28, +32 = nur vorwärts, +64 = nur rückwärts, AUS = unbenutzt
// Für eine neue Lok nur diese Zeile anpassen. Später geht alles auch per CV.
const uint8_t AUS = 255, VOR = 32, RUECK = 64;
const uint8_t ANZAHL_AUSGAENGE = 10;
const uint8_t AUSGANG_STANDARD[ANZAHL_AUSGAENGE] = {
//  CV70   CV71     CV72  CV73  CV74              CV75              CV76  CV77  CV78              CV79
//  LV     LH       LZ    ZF1   ZF2               ZF3               ZF4   GP8   GP9 (Servo 1)     GP10 (Servo 2)
    VOR+0, RUECK+0, 0,    1,    SERVOS ? AUS : 2, SERVOS ? AUS : 3, AUS,  AUS,  SERVOS ? 2 : AUS, SERVOS ? 3 : AUS };

// ======================== Motor ========================
const int PWM_FREQUENCY       = 20000;  // 20 kHz Motor-PWM
const unsigned long MOTOR_TICK_MS = 10; // so oft wird die Anfahr-/Bremskurve gerechnet

// ======================== Servos ========================
const int PWM_FREQUENCY_SERVO = 50;     // 50 Hz -> 20 ms Periode

// ======================== Schienensystem-Erkennung ========================
const unsigned long DIGITAL_ERKENNUNGS_ZEIT = 250; // ms nach dem Start, in denen auf gültige DCC-Pakete gewartet wird
const unsigned long ANALOG_MAX_FLANKEN      = 100; // ab so vielen Flanken im Fenster ist "irgendein Digitalsignal" da -> NICHT analog fahren

// ======================== DCC Bit-Timing (gemessen wird die HIGH-Phase in µs) ========================
// 1-Bit: nominal 58 µs  (NMRA Decoder: 52..64 µs)
const uint32_t EINS_BIT_MIN = 48;
const uint32_t EINS_BIT_MAX = 72;
// 0-Bit: nominal 100..116 µs, laut NMRA bis 10 000 µs (gedehnte Nullen)
const uint32_t NULL_BIT_MIN = 90;
const uint32_t NULL_BIT_MAX = 10000;

const uint8_t  PRAEAMBEL_MIN_BITS = 10;  // NMRA: Decoder muss ab 10 Einsen synchronisieren
const uint8_t  DCC_MAX_BYTES      = 6;   // inkl. Prüfbyte
const uint8_t  DCC_QUEUE_GROESSE  = 8;   // Pakete, die zwischengespeichert werden können

// Funk (ESP-NOW) von der Zentrale. Das sind nur die Standardwerte, eingestellt wird per CV60 / CV61.
const uint8_t FUNK_STANDARD = 0;   // CV60: 0 = aus, 1 = zusätzlich zum DCC-Gleis, 2 = auch ohne DCC (Gleichspannung, kein Analogfahren)
const uint8_t FUNK_KANAL    = 1;   // CV61: muss WLAN_KANAL der Zentrale entsprechen

#endif // DEFINES_H
