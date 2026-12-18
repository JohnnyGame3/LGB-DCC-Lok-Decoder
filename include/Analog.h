#ifndef ANALOG_H
#define ANALOG_H

#include <Arduino.h>

enum Betriebsmodus : uint8_t { MODUS_UNBEKANNT, MODUS_DIGITAL, MODUS_ANALOG };
extern Betriebsmodus betriebsmodus;

void ModusStart();                          // Erkennungsfenster starten (in setup() nach SetupDcc())
void ModusPruefen(bool gueltigesPaket);     // in loop() aufrufen
void AnalogSteuerung();                     // Analoge Ansteuerung der H-Brücke und Lichter

#endif // ANALOG_H
