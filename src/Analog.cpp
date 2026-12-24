#include <Arduino.h>
#include "Analog.h"
#include "Defines.h"
#include "CV.h"
#include "BitErkennung.h"
#include "Decoder.h"
#include "OutputVerarbeitung.h"

Betriebsmodus betriebsmodus = MODUS_UNBEKANNT;
static unsigned long fensterStart = 0;

void ModusStart()
{
    betriebsmodus = MODUS_UNBEKANNT;
    fensterStart = millis();
    FlankenAbholen();
    EinsBitsAbholen();
}

// Regeln:
//  - Ein gültiges DCC-Paket (Prüfsumme stimmt) bedeutet IMMER digital, auch nachträglich.
//  - Analog gibt es nur, wenn nach DIGITAL_ERKENNUNGS_ZEIT kein DCC-typisches Signal da ist
//    (DCC-typisch = viele Pulse von ca. 58 µs Länge) und Analog in CV29 erlaubt ist.
//    Analogfahrregler mit Pulsen (PWM) werden so richtig als analog erkannt, weil ihre Pulse nicht 58 µs lang sind.
//  - Digital -> Analog schaltet sich nie von selbst um (ein kurzer Kontaktverlust darf die Lok nicht auf Vollgas schicken).
static const uint32_t DIGITAL_MIN_EINSBITS = 20;

void ModusPruefen(bool gueltigesPaket)
{
    if (gueltigesPaket)
    {
        if (betriebsmodus != MODUS_DIGITAL) DiagModus(MODUS_DIGITAL, 0, 0);
        betriebsmodus = MODUS_DIGITAL;
        return;
    }
    if (betriebsmodus != MODUS_UNBEKANNT) return;
    if (millis() - fensterStart < DIGITAL_ERKENNUNGS_ZEIT) return;

    uint32_t flanken = FlankenAbholen();
    uint32_t eins = EinsBitsAbholen();
    fensterStart = millis();

    bool digitalSignal = eins >= DIGITAL_MIN_EINSBITS;      // Digitalsignal da, nur (noch) nicht lesbar -> weiter warten
    // CV60 = 2: nicht analog losfahren, sondern stehen bleiben und auf Funk warten
    if (!digitalSignal && (CVLesen(CV_KONFIG) & CV29_ANALOG) && CVLesen(CV_FUNK) != 2) betriebsmodus = MODUS_ANALOG;
    DiagModus(betriebsmodus, flanken, eins);
}

// Richtung über die Polarität am DCC-Pin, Motor voll durchgeschaltet (Geschwindigkeit = Gleisspannung).
// Der Motor wird dabei über die Kurve (CV2/CV3/CV4, MotorTick) hochgefahren und nicht mit einem Schlag eingeschaltet:
// der Einschaltstrom ließ bei schwacher Gleisspannung die Versorgung einbrechen (Licht zuckt, ESP startet neu).
void AnalogSteuerung()
{
    bool vor = (digitalRead(DCC_PIN) == HIGH);
    if (ANALOG_INVERTIERT) vor = !vor;

    MotorZiel(100.0f, vor);
    F1Schalten(true);
    F0Schalten(true);
}
