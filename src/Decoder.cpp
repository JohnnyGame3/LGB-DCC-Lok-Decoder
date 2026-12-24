#include "FunkEmpfang.h"
#include "Analog.h"
#include <Arduino.h>
#include "Decoder.h"
#include "CV.h"
#include "OutputVerarbeitung.h"
#include "CV.h"

#ifndef OTA_PER_F28
#define OTA_PER_F28 0
#endif

// 1 = Diagnose (Serial-Ausgabe + Mitschrift im Flash), 0 = aus (im Normalbetrieb auf 0 lassen!)
#define DEBUG_SERIAL 1

#if DEBUG_SERIAL
  #define DBG(...) do { if (Serial) Serial.printf(__VA_ARGS__); } while (0)

  // Mitschrift: wird im Flash abgelegt, damit man sie später per USB lesen kann (Gleis und USB gleichzeitig geht ja nicht)
  struct LogEintrag { uint8_t typ; uint8_t len; uint8_t d[4]; uint16_t t10; };   // t10 = Zeit seit Start in 10 ms
  static const uint8_t LOG_MAX = 100;
  static LogEintrag logPuffer[LOG_MAX];
  static uint8_t logAnzahl = 0;
  static bool logNeu = false;
  static bool logAusgegeben = false;
  static unsigned long logLetzteMs = 0;

  static void LogEintragen(char typ, const uint8_t* d, uint8_t len)
  {
      LogEintrag e;
      memset(&e, 0, sizeof(e));
      e.typ = (uint8_t)typ;
      e.len = len;
      for (uint8_t i = 0; i < 4 && i < len; i++) e.d[i] = d[i];
      e.t10 = (uint16_t)(millis() / 10);
      if (logAnzahl > 0)                      // gleicher Eintrag direkt hintereinander -> nur einmal
      {
          const LogEintrag& l = logPuffer[logAnzahl - 1];
          if (l.typ == e.typ && l.len == e.len && memcmp(l.d, e.d, 4) == 0) return;
      }
      if (logAnzahl >= LOG_MAX)               // voll: ältesten Eintrag verwerfen, die NEUESTEN bleiben erhalten
      {
          memmove(&logPuffer[0], &logPuffer[1], (LOG_MAX - 1) * sizeof(LogEintrag));
          logAnzahl = LOG_MAX - 1;
      }
      logPuffer[logAnzahl++] = e;
      logNeu = true;
      logLetzteMs = millis();
  }
  static void LogB() { LogEintragen('B', nullptr, 0); }
  static void LogR() { LogEintragen('R', nullptr, 0); }
  static void LogS(const uint8_t* d, bool ack) { uint8_t x[4] = { d[0], d[1], d[2], (uint8_t)(ack ? 1 : 0) }; LogEintragen('S', x, 4); }
  static void LogX(const uint8_t* d) { LogEintragen('X', d, 3); }
  static void LogG(const uint8_t* d) { LogEintragen('G', d, 2); }
  static void LogP(uint16_t cv, uint8_t wert, bool ok) { uint8_t x[4] = { (uint8_t)(cv & 0xFF), (uint8_t)(cv >> 8), wert, (uint8_t)(ok ? 1 : 0) }; LogEintragen('P', x, 4); }
  static void LogU(const uint8_t* d, uint8_t n) { LogEintragen('U', d, n > 4 ? 4 : n); }
  static void LogM(uint8_t modus, uint32_t flanken, uint32_t eins)
  {
      uint16_t f = flanken > 65535 ? 65535 : (uint16_t)flanken;
      uint8_t x[4] = { modus, (uint8_t)(f & 0xFF), (uint8_t)(f >> 8), (uint8_t)(eins > 255 ? 255 : eins) };
      LogEintragen('M', x, 4);
  }

  static void LogLaden()
  {
      size_t n = SpeicherBlobLesen("dbglog", logPuffer, sizeof(logPuffer));
      logAnzahl = (uint8_t)(n / sizeof(LogEintrag));
      logNeu = false;
      logAusgegeben = false;
  }

  static void LogAusgeben()
  {
      Serial.printf("\n=== Mitschrift (%u Eintraege) ===\n", (unsigned)logAnzahl);
      for (uint8_t i = 0; i < logAnzahl; i++)
      {
          const LogEintrag& e = logPuffer[i];
          Serial.printf("%6.2f s  ", e.t10 / 100.0);
          switch (e.typ)
          {
              case 'B': Serial.printf("--- Decoder gestartet ---\n"); break;
              case 'R': Serial.printf("Reset-Paket\n"); break;
              case 'M':
                  if (e.d[0] == 1) Serial.printf("Modus: DIGITAL (gueltiges Paket empfangen)\n");
                  else Serial.printf("Modus-Pruefung: %s (Flanken %u, 1-Bit-Pulse %u)\n", e.d[0] == 2 ? "ANALOG" : "noch unbekannt",
                                     (unsigned)(e.d[1] | (e.d[2] << 8)), (unsigned)e.d[3]);
                  break;
              case 'S':
              {
                  unsigned cv = ((((unsigned)e.d[0] & 3) << 8) | e.d[1]) + 1;
                  unsigned cc = (e.d[0] >> 2) & 3;
                  Serial.printf("Service-Paket %02X %02X %02X: CV%u %s Wert %u -> %s\n", e.d[0], e.d[1], e.d[2], cv,
                                cc == 1 ? "PRUEFEN" : cc == 3 ? "SCHREIBEN" : cc == 2 ? "BIT" : "?", (unsigned)e.d[2],
                                e.d[3] ? "Quittung gesendet" : "keine Quittung / abgelehnt");
                  break;
              }
              case 'X': Serial.printf("Service-Paket %02X %02X %02X ABGELEHNT (kein Reset davor)\n", e.d[0], e.d[1], e.d[2]); break;
              case 'G': Serial.printf("Register/Paged-Paket %02X %02X (wird nicht unterstuetzt)\n", e.d[0], e.d[1]); break;
              case 'P': Serial.printf("Betrieb (POM): CV%u = %u -> %s\n", (unsigned)(e.d[0] | (e.d[1] << 8)), (unsigned)e.d[2], e.d[3] ? "ok" : "ABGELEHNT"); break;
              case 'U':
                  Serial.printf("Anderes Paket (%u Bytes):", (unsigned)e.len);
                  for (uint8_t k = 0; k < e.len && k < 4; k++) Serial.printf(" %02X", e.d[k]);
                  Serial.printf("\n");
                  break;
              default: Serial.printf("?\n");
          }
      }
      Serial.printf("=== Ende ===\n");
  }

  static void LogTick()
  {
      // 300 ms nach dem letzten Ereignis in den Flash schreiben (nicht mitten im Paketstrom)
      if (logNeu && millis() - logLetzteMs > 300)
      {
          SpeicherBlobSchreiben("dbglog", logPuffer, logAnzahl * sizeof(LogEintrag));
          logNeu = false;
      }
      // Ist USB verbunden: Mitschrift ausgeben und löschen
      if (!logAusgegeben && Serial)
      {
          LogAusgeben();
          SpeicherLoeschen("dbglog");
          logAnzahl = 0;
          logNeu = false;
          logAusgegeben = true;
      }
  }
#else
  #define DBG(...) ((void)0)
  static void LogB() {}
  static void LogR() {}
  static void LogS(const uint8_t*, bool) {}
  static void LogX(const uint8_t*) {}
  static void LogG(const uint8_t*) {}
  static void LogP(uint16_t, uint8_t, bool) {}
  static void LogU(const uint8_t*, uint8_t) {}
  static void LogM(uint8_t, uint32_t, uint32_t) {}
  static void LogTick() {}
#endif

void DiagModus(uint8_t modus, uint32_t flanken, uint32_t einsBits)
{
    LogM(modus, flanken, einsBits);
}

static const uint8_t ANZAHL_FUNKTIONEN = 29;    // F0..F28
static bool funktionen[ANZAHL_FUNKTIONEN];
static bool gruppe1Empfangen = false;           // schon einmal F0-F4 vom Gleis gehört?

static unsigned long letztesPaketMs = 0;
static unsigned long letzterResetMs = 0;
static bool resetGesehen = false;

static const unsigned long SERVICE_FENSTER_MS = 1000;        // so lange nach einem Reset-Paket gelten Service-Befehle
static const unsigned long SERVICE_START_FENSTER_MS = 2000;  // ...und in den ersten Sekunden nach dem Start: das Reset-Paket kam
                                                             // dann oft schon, BEVOR der ESP32 hochgefahren war    // Service-Mode-Befehle nur kurz nach einem Reset-Paket

void DecoderSetup()
{
    for (uint8_t i = 0; i < ANZAHL_FUNKTIONEN; i++) funktionen[i] = false;
    gruppe1Empfangen = false;
    resetGesehen = false;
    letztesPaketMs = millis();
#if DEBUG_SERIAL
    Serial.begin(115200);
    LogLaden();
    LogB();
    DBG("\nDecoder gestartet, Adresse %u, CV29=%u\n", (unsigned)AktuelleAdresse(), (unsigned)CVLesen(CV_KONFIG));
#endif
}

bool FunktionZustand(uint8_t nr)
{
    return (nr < ANZAHL_FUNKTIONEN) ? funktionen[nr] : false;
}

uint16_t AktuelleAdresse()
{
    if (CVLesen(CV_KONFIG) & CV29_LANGE_ADRESSE)
        return (uint16_t)(((CVLesen(CV_ADRESSE_LANG_H) & 0x3F) << 8) | CVLesen(CV_ADRESSE_LANG_L));
    return CVLesen(CV_ADRESSE_KURZ);
}

// ======================== Geschwindigkeit ========================

// Fahrstufe -> PWM in %, Kennlinie aus Vstart (CV2), Vmid (CV6) und Vhigh (CV5)
static float StufeZuDuty(int stufe, int maxStufe)
{
    float vstart = CVLesen(CV_VSTART) * 100.0f / 255.0f;
    uint8_t high = CVLesen(CV_VHIGH);
    float vhigh = (high == 0 ? 255 : high) * 100.0f / 255.0f;       // 0 wird wie 255 behandelt
    if (vhigh < vstart) vhigh = vstart;
    uint8_t mid = CVLesen(CV_VMID);
    float vmid = (mid == 0) ? (vstart + vhigh) / 2.0f : mid * 100.0f / 255.0f;
    if (vmid < vstart) vmid = vstart;
    if (vmid > vhigh)  vmid = vhigh;

    float x = (maxStufe > 1) ? (float)(stufe - 1) / (float)(maxStufe - 1) : 1.0f;   // 0..1
    float duty = (x <= 0.5f) ? vstart + (vmid - vstart) * (x / 0.5f)
                             : vmid + (vhigh - vmid) * ((x - 0.5f) / 0.5f);
    if (duty < vstart) duty = vstart;
    if (duty > 100.0f) duty = 100.0f;
    return duty;
}

// stufe 0 = Halt, notHalt = sofort stoppen
static void FahrtAnwenden(bool vorwaerts, int stufe, int maxStufe, bool notHalt)
{
    bool vor = vorwaerts != ((CVLesen(CV_KONFIG) & CV29_RICHTUNG_UMKEHR) != 0);
    MotorZiel((stufe > 0 && !notHalt) ? StufeZuDuty(stufe, maxStufe) : 0.0f, vor);
    if (notHalt) MotorNotHalt();
}

// Basis-Fahrbefehl 01DCSSSS (14 oder 28 Stufen je nach CV29 Bit 1)
static void FahrbefehlBasis(uint8_t b)
{
    bool vor = (b & 0x20) != 0;
    bool c   = (b & 0x10) != 0;
    uint8_t s = b & 0x0F;

    if (CVLesen(CV_KONFIG) & CV29_28_STUFEN)
    {
        if (s == 0)      FahrtAnwenden(vor, 0, 28, false);
        else if (s == 1) FahrtAnwenden(vor, 0, 28, true);
        else             FahrtAnwenden(vor, ((s - 2) << 1) + 1 + (c ? 1 : 0), 28, false);   // Stufe 1..28
    }
    else
    {
        funktionen[0] = c;      // bei 14 Stufen ist Bit 4 das Licht
        if (s == 0)      FahrtAnwenden(vor, 0, 14, false);
        else if (s == 1) FahrtAnwenden(vor, 0, 14, true);
        else             FahrtAnwenden(vor, s - 1, 14, false);                              // Stufe 1..14
    }
}

// 126-Stufen-Befehl: 0x3F, dann DSSSSSSS
static void Fahrbefehl126(uint8_t b)
{
    bool vor = (b & 0x80) != 0;
    uint8_t s = b & 0x7F;
    if (s == 0)      FahrtAnwenden(vor, 0, 126, false);
    else if (s == 1) FahrtAnwenden(vor, 0, 126, true);
    else             FahrtAnwenden(vor, s - 1, 126, false);                                 // Stufe 1..126
}

// ======================== Funktionen ========================

static void FunktionsBits(uint8_t ab, uint8_t bits, uint8_t anzahl)
{
    for (uint8_t i = 0; i < anzahl; i++)
        if (ab + i < ANZAHL_FUNKTIONEN) funktionen[ab + i] = ((bits >> i) & 1) != 0;
}

void Funktion()
{
#if OTA_PER_F28
    // F28 bei stehender Lok 2 Sekunden lang an: Update-Modus (wie CV99 = 42, aber ohne Programmer)
    static unsigned long f28Seit = 0;
    if (funktionen[28] && MotorSteht())
    {
        if (f28Seit == 0) f28Seit = millis();
        else if (millis() - f28Seit > 2000) UpdateAnfordern();
    }
    else f28Seit = 0;
#endif
    F0Schalten(funktionen[0]);      // immer wieder, wegen Richtungswechsel
    F1Schalten(funktionen[1]);

    // Servos erst ansteuern, wenn der Decoder wirklich einen Funktionsbefehl gehört hat.
    // Sonst würde der "Standardzustand" (alles aus) die Servos beim Einschalten bewegen.
    if (!SERVOS || gruppe1Empfangen)
    {
        F2Schalten(funktionen[2]);
        F3Schalten(funktionen[3]);
    }
}

// ======================== CV-Zugriff im Betrieb (POM) ========================

// b[0] = 1110CCAA, b[1] = CV-Nummer - 1 (untere 8 Bit), b[2] = Daten
static void CvBefehl(const uint8_t* b)
{
    uint16_t cv = (uint16_t)((((uint16_t)(b[0] & 0x03)) << 8) | b[1]) + 1;
    uint8_t cc = (b[0] >> 2) & 0x03;

    if (cc == 0x03)                                     // Byte schreiben
    {
        bool ok = CVSchreiben(cv, b[2]);
        (void)ok;
        DBG("POM: CV%u = %u -> %s\n", (unsigned)cv, (unsigned)b[2], ok ? "geschrieben" : "ABGELEHNT");
        LogP(cv, b[2], ok);
    }
    else if (cc == 0x02 && (b[2] & 0xE0) == 0xE0)       // Bit schreiben: 111KDBBB
    {
        if (b[2] & 0x10)
        {
            uint8_t bit = b[2] & 0x07;
            uint8_t wert = (b[2] >> 3) & 0x01;
            uint8_t alt = CVLesen(cv);
            uint8_t neu = (uint8_t)((alt & ~(1 << bit)) | (wert << bit));
            bool ok = CVSchreiben(cv, neu);
            LogP(cv, neu, ok);
        }
    }
    // cc == 0x01 (Verify) ist im Betrieb ohne RailCom nicht beantwortbar -> ignorieren
}

// ======================== Service-Mode (Programmiergleis) ========================

// d = [0111CCAA][CV-1 low][Daten][Prüfbyte], Quittung = kurzer Stromimpuls am Motor
static void ServiceModeBefehl(const uint8_t* d)
{
    static uint8_t letztes[3] = {0, 0, 0};
    static unsigned long letzteZeit = 0;
    static bool vorhanden = false;

    unsigned long jetzt = millis();
    bool gleich = vorhanden && letztes[0] == d[0] && letztes[1] == d[1] && letztes[2] == d[2];
    if (gleich && jetzt - letzteZeit < 100) { letzteZeit = jetzt; return; }   // (keine Ausgabe, sonst Flut)   // Wiederholungen nicht mehrfach quittieren
    letztes[0] = d[0]; letztes[1] = d[1]; letztes[2] = d[2];
    letzteZeit = jetzt;
    vorhanden = true;

    uint16_t cv = (uint16_t)((((uint16_t)(d[0] & 0x03)) << 8) | d[1]) + 1;
    uint8_t cc = (d[0] >> 2) & 0x03;
    bool ack = false;

    if (cc == 0x01)                                     // Byte prüfen
    {
        ack = CVGueltig(cv) && CVLesen(cv) == d[2];
    }
    else if (cc == 0x03)                                // Byte schreiben
    {
        ack = CVSchreiben(cv, d[2]);
    }
    else if (cc == 0x02 && (d[2] & 0xE0) == 0xE0)       // Bit prüfen / schreiben
    {
        uint8_t bit = d[2] & 0x07;
        uint8_t wert = (d[2] >> 3) & 0x01;
        if (CVGueltig(cv))
        {
            uint8_t alt = CVLesen(cv);
            if (d[2] & 0x10) ack = CVSchreiben(cv, (uint8_t)((alt & ~(1 << bit)) | (wert << bit)));
            else             ack = (((alt >> bit) & 1) == wert);
        }
    }
    LogS(d, ack);
    DBG("Service: CV%u, Befehl %s, Wert %u -> %s\n", (unsigned)cv,
        cc == 0x01 ? "PRUEFEN" : cc == 0x03 ? "SCHREIBEN" : cc == 0x02 ? "BIT" : "?",
        (unsigned)d[2], ack ? "Quittung gesendet" : "keine Quittung");
    if (ack) MotorAckImpuls();
}

// ======================== Paket-Auswertung ========================

// Prüft, ob das Paket an uns adressiert ist. start = Index des ersten Befehlsbytes
static bool AdresseErkennen(const uint8_t* d, uint8_t n, uint8_t& start)
{
    if (CVLesen(CV_KONFIG) & CV29_LANGE_ADRESSE)
    {
        if (n < 3) return false;
        if (d[0] == CVLesen(CV_ADRESSE_LANG_H) && d[1] == CVLesen(CV_ADRESSE_LANG_L)) { start = 2; return true; }
        return false;
    }
    uint8_t kurz = CVLesen(CV_ADRESSE_KURZ);
    if (kurz != 0 && d[0] == kurz) { start = 1; return true; }
    return false;
}

static void Befehl(const uint8_t* b, uint8_t n)
{
    uint8_t i0 = b[0];

    if ((i0 & 0xC0) == 0x40)                    FahrbefehlBasis(i0);
    else if (i0 == 0x3F && n >= 2)              Fahrbefehl126(b[1]);
    else if ((i0 & 0xE0) == 0x80)               // Gruppe 1: 100 F0 F4 F3 F2 F1
    {
        funktionen[0] = (i0 & 0x10) != 0;
        FunktionsBits(1, i0, 4);
        gruppe1Empfangen = true;
    }
    else if ((i0 & 0xE0) == 0xA0)               // Gruppe 2: 101S DDDD  (S=1: F5-F8, S=0: F9-F12)
    {
        FunktionsBits((i0 & 0x10) ? 5 : 9, i0, 4);
    }
    else if (i0 == 0xDE && n >= 2)              FunktionsBits(13, b[1], 8);     // F13-F20
    else if (i0 == 0xDF && n >= 2)              FunktionsBits(21, b[1], 8);     // F21-F28
    else if ((i0 & 0xF0) == 0xE0 && n >= 3)     CvBefehl(b);                    // CV-Zugriff im Betrieb
}

void PaketVerarbeiten(const DccPaket& p)
{
    const uint8_t* d = p.daten;
    uint8_t n = p.laenge - 1;                   // ohne Prüfbyte
    letztesPaketMs = millis();

    if (d[0] == 0x00)                           // Broadcast
    {
        if (n == 2 && d[1] == 0x00)             // Reset-Paket
        {
            letzterResetMs = letztesPaketMs;
            resetGesehen = true;
            LogR();
            MotorZiel(0, LichtVorwaerts());
        }
        else if (n >= 2 && (d[1] & 0xC0) == 0x40 && ((d[1] & 0x0F) == 0x01))      // Broadcast-Nothalt (28/14 Stufen)
        {
            MotorZiel(0, LichtVorwaerts());
            MotorNotHalt();
        }
        return;
    }
    if (d[0] == 0xFF) return;                   // Idle-Paket

    // Service-Mode: 0111CCAA, nur kurz nach einem Reset-Paket
    if (n == 3 && (d[0] & 0xF0) == 0x70)
    {
        if ((resetGesehen && letztesPaketMs - letzterResetMs < SERVICE_FENSTER_MS) || millis() < SERVICE_START_FENSTER_MS) ServiceModeBefehl(d);
        else { DBG("Service-Paket %02X %02X %02X ABGELEHNT: kein Reset-Paket davor\n", d[0], d[1], d[2]); LogX(d); }
        return;
    }
    if (n == 2 && (d[0] & 0xF0) == 0x70)        // 0111CRRR: Register-/Paged-Mode, wird NICHT unterstützt
    {
        DBG("Register/Paged-Mode-Paket %02X %02X (nicht unterstuetzt)\n", d[0], d[1]);
        LogG(d);
        return;
    }

    uint8_t start = 0;
    if (!AdresseErkennen(d, n, start))
    {
        if (resetGesehen && letztesPaketMs - letzterResetMs < 1000) LogU(d, n);   // fremdes Paket kurz nach Reset: Programmiergleis?
        return;
    }
    if (start >= n) return;
    Befehl(d + start, n - start);
}

bool DCCPaket()
{
    LogTick();
    bool gesehen = false;
    DccPaket p;
    while (PaketHolen(p))
    {
        PaketVerarbeiten(p);
        gesehen = true;
    }
    // Funkpakete: CV60 = 1 zählt nur im Digitalbetrieb. Bei CV60 = 2 schaltet ein Paket
    // an die eigene Adresse auch ohne DCC-Signal auf Digital.
    while (FunkPaketHolen(p))
    {
        uint8_t funk = CVLesen(CV_FUNK);
        uint8_t start = 0;
        if (funk == 2 && betriebsmodus != MODUS_DIGITAL && AdresseErkennen(p.daten, p.laenge - 1, start))
            betriebsmodus = MODUS_DIGITAL;
        if (funk != 0 && betriebsmodus == MODUS_DIGITAL) PaketVerarbeiten(p);
    }
    return gesehen;
}

// CV11: Wenn länger als n Sekunden gar kein Paket mehr kommt, kontrolliert anhalten
void SignalTimeoutPruefen()
{
    uint8_t t = CVLesen(CV_TIMEOUT);
    if (t == 0) return;
    if (millis() - letztesPaketMs > t * 1000UL) MotorZiel(0, LichtVorwaerts());
}
