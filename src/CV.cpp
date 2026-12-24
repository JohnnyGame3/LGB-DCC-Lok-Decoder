#include <Arduino.h>
#include <Preferences.h>
#include "CV.h"
#include "Defines.h"

#ifndef CV_NEU_AUS_DEFINES
#define CV_NEU_AUS_DEFINES 0
#endif

struct CvEintrag
{
    uint16_t nr;
    uint8_t  standard;
    uint8_t  minimum;
    uint8_t  maximum;
};

static const CvEintrag CV_TABELLE[] =
{
    { CV_ADRESSE_KURZ,     (uint8_t)LOK_ADRESSE,             1,   127 },
    { CV_VSTART,           (uint8_t)((MIN_PROZENT*255)/100), 0,   255 },
    { CV_BESCHLEUNIGUNG,   5,                                0,   255 },
    { CV_BREMSZEIT,        5,                                0,   255 },
    { CV_VHIGH,            255,                              0,   255 },
    { CV_VMID,             0,                                0,   255 },
    { CV_PWM_FREQUENZ,     200,                              10,  255 },
    { CV_VERSION,          DECODER_VERSION,    DECODER_VERSION,    DECODER_VERSION },
    { CV_HERSTELLER,       DECODER_HERSTELLER, DECODER_HERSTELLER, DECODER_HERSTELLER },
    { CV_TIMEOUT,          2,                                0,   255 },
    { CV_ADRESSE_LANG_H,   192,                              192, 231 },
    { CV_ADRESSE_LANG_L,   0,                                0,   255 },
    { CV_KONFIG,           CV29_28_STUFEN | CV29_ANALOG,     0,   255 },
    { CV_SERVO1_AUS,       200,                              50,  250 },
    { CV_SERVO1_AN,        100,                              50,  250 },
    { CV_SERVO2_AUS,       100,                              50,  250 },
    { CV_SERVO2_AN,        200,                              50,  250 },
    { CV_SERVO_SPEED,      15,                               0,   255 },
    { CV_SERVO_ABSCHALTEN, 10,                               0,   255 },
    { CV_FUNK,             FUNK_STANDARD,                    0,   2 },
    { CV_FUNK_KANAL,       FUNK_KANAL,                       1,   13 },
    { CV_AUSGANG + 0,      AUSGANG_STANDARD[0],              0,   255 },
    { CV_AUSGANG + 1,      AUSGANG_STANDARD[1],              0,   255 },
    { CV_AUSGANG + 2,      AUSGANG_STANDARD[2],              0,   255 },
    { CV_AUSGANG + 3,      AUSGANG_STANDARD[3],              0,   255 },
    { CV_AUSGANG + 4,      AUSGANG_STANDARD[4],              0,   255 },
    { CV_AUSGANG + 5,      AUSGANG_STANDARD[5],              0,   255 },
    { CV_AUSGANG + 6,      AUSGANG_STANDARD[6],              0,   255 },
    { CV_AUSGANG + 7,      AUSGANG_STANDARD[7],              0,   255 },
    { CV_AUSGANG + 8,      AUSGANG_STANDARD[8],              0,   255 },
    { CV_AUSGANG + 9,      AUSGANG_STANDARD[9],              0,   255 },
};
static const int CV_ANZAHL = sizeof(CV_TABELLE) / sizeof(CV_TABELLE[0]);

static uint8_t     cvWerte[CV_ANZAHL];   // RAM-Kopie, damit Lesen schnell ist
static Preferences prefs;
static bool neustart = false;
static uint8_t funkAnforderung = 0;

bool NeustartAngefordert()
{
    return neustart;
}

void UpdateAnfordern()
{
    prefs.putUChar("ota", 1);
    neustart = true;
}

static int Suche(uint16_t cv)
{
    for (int i = 0; i < CV_ANZAHL; i++)
        if (CV_TABELLE[i].nr == cv) return i;
    return -1;
}

static void Schluessel(uint16_t cv, char* puffer)
{
    snprintf(puffer, 8, "cv%u", (unsigned)cv);
}

void CVSetup()
{
    prefs.begin("dccdec", false);
#if CV_NEU_AUS_DEFINES
    {   // Ist dieses Programm neu gebaut worden (Defines.h geändert), CVs einmalig auf die Werte aus Defines.h setzen
        const char* stand = __DATE__ " " __TIME__;
        uint32_t h = 5381;
        for (const char* p = stand; *p; p++) h = h * 33 + (uint8_t)*p;
        if (prefs.getUInt("bld", 0) != h) { CVWerkseinstellung(); prefs.putUInt("bld", h); }
    }
#endif
    for (int i = 0; i < CV_ANZAHL; i++)
    {
        char key[8];
        Schluessel(CV_TABELLE[i].nr, key);
        uint8_t w = prefs.getUChar(key, CV_TABELLE[i].standard);
        if (w < CV_TABELLE[i].minimum || w > CV_TABELLE[i].maximum) w = CV_TABELLE[i].standard;
        cvWerte[i] = w;
    }
}

uint16_t CVNummer(int index)
{
    return (index >= 0 && index < CV_ANZAHL) ? CV_TABELLE[index].nr : 0;
}

uint8_t FunkAnforderung()
{
    uint8_t k = funkAnforderung;
    funkAnforderung = 0;
    return k;
}

bool CVGueltig(uint16_t cv)
{
    return Suche(cv) >= 0;
}

uint8_t CVLesen(uint16_t cv)
{
    int i = Suche(cv);
    return (i >= 0) ? cvWerte[i] : 0;
}

void CVWerkseinstellung()
{
    for (int i = 0; i < CV_ANZAHL; i++)
    {
        char key[8];
        Schluessel(CV_TABELLE[i].nr, key);
        cvWerte[i] = CV_TABELLE[i].standard;
        prefs.putUChar(key, cvWerte[i]);
    }
    prefs.remove("sv0");    // gespeicherte Servo-Positionen vergessen
    prefs.remove("sv1");
}

bool CVSchreiben(uint16_t cv, uint8_t wert)
{
    if (cv == CV_HERSTELLER)            // Standard-Trick: CV8 = 8 -> Werkseinstellung
    {
        if (wert == 8) { CVWerkseinstellung(); return true; }
        return wert == DECODER_HERSTELLER;
    }

    if (cv == CV_FUNK_JETZT)            // Funk vorübergehend einschalten, Wert = Kanal
    {
        if (wert < 1 || wert > 13) return false;
        funkAnforderung = wert;
        return true;
    }

    if (cv == CV_UPDATE)                // CV99 = 42: beim nächsten Start nicht fahren, sondern per WLAN aktualisieren
    {
        if (wert != 42) return false;
        UpdateAnfordern();
        return true;
    }

    int i = Suche(cv);
    if (i < 0) return false;
    if (wert < CV_TABELLE[i].minimum || wert > CV_TABELLE[i].maximum) return false;

    if (cvWerte[i] != wert)             // nur schreiben, wenn sich etwas ändert (schont den Flash)
    {
        cvWerte[i] = wert;
        char key[8];
        Schluessel(cv, key);
        prefs.putUChar(key, wert);
    }
    return true;
}

uint8_t SpeicherLesen(const char* schluessel, uint8_t standard)
{
    return prefs.getUChar(schluessel, standard);
}

void SpeicherSchreiben(const char* schluessel, uint8_t wert)
{
    prefs.putUChar(schluessel, wert);
}

size_t SpeicherBlobSchreiben(const char* schluessel, const void* daten, size_t laenge)
{
    return prefs.putBytes(schluessel, daten, laenge);
}

size_t SpeicherBlobLesen(const char* schluessel, void* puffer, size_t maxLaenge)
{
    if (!prefs.isKey(schluessel)) return 0;
    return prefs.getBytes(schluessel, puffer, maxLaenge);
}

void SpeicherLoeschen(const char* schluessel)
{
    prefs.remove(schluessel);
}
