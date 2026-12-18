#include <Arduino.h>
#include "Analog.h"
#include "Defines.h"
#include "CV.h"
#include "BitErkennung.h"
#include "OutputVerarbeitung.h"

Betriebsmodus betriebsmodus = MODUS_UNBEKANNT;
static unsigned long fensterStart = 0;

void ModusStart()
{
    betriebsmodus = MODUS_UNBEKANNT;
    fensterStart = millis();
    FlankenAbholen();
}

// Regeln:
//  - Ein gültiges DCC-Paket (Prüfsumme stimmt) bedeutet IMMER digital, auch nachträglich.
//  - Analog gibt es nur, wenn nach DIGITAL_ERKENNUNGS_ZEIT weder Pakete noch ein Digitalsignal da sind
//    und Analog in CV29 erlaubt ist. Digital -> Analog schaltet sich nie von selbst um
//    (ein kurzer Kontaktverlust darf die Lok nicht auf Vollgas schicken).
void ModusPruefen(bool gueltigesPaket)
{
    if (gueltigesPaket) { betriebsmodus = MODUS_DIGITAL; return; }
    if (betriebsmodus != MODUS_UNBEKANNT) return;
    if (millis() - fensterStart < DIGITAL_ERKENNUNGS_ZEIT) return;

    uint32_t flanken = FlankenAbholen();
    fensterStart = millis();
    if (flanken >= ANALOG_MAX_FLANKEN) return;                  // Digitalsignal da, nur (noch) nicht lesbar -> weiter warten
    if (CVLesen(CV_KONFIG) & CV29_ANALOG) betriebsmodus = MODUS_ANALOG;
}

// Richtung über die Polarität am DCC-Pin, Motor immer voll durchgeschaltet (Geschwindigkeit = Gleisspannung)
void AnalogSteuerung()
{
    bool vor = (digitalRead(DCC_PIN) == HIGH);
    if (ANALOG_INVERTIERT) vor = !vor;

    MotorDirekt(100.0f, vor);
    F1Schalten(true);
    F0Schalten(true);
}