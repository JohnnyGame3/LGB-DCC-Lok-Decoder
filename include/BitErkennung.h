// BITERKENNUNG.h
#ifndef BITERKENNUNG_H
#define BITERKENNUNG_H

#include <Arduino.h>
#include "Defines.h"

// Ein komplett empfangenes und per XOR geprüftes DCC-Paket (inkl. Prüfbyte am Ende)
struct DccPaket
{
    uint8_t laenge;
    uint8_t daten[DCC_MAX_BYTES];
};

void SetupDcc();                                          // Interrupt aktivieren
void IRAM_ATTR ErkenneDccSignal();                        // der Interrupt selbst
void IRAM_ATTR DccFlanke(bool pegel, uint32_t jetztUs);   // Kern der Auswertung (auch am PC testbar)
bool PaketHolen(DccPaket& paket);                         // nächstes Paket aus der Warteschlange, false = keins da
uint32_t FlankenAbholen();                                // Anzahl Flanken seit dem letzten Aufruf

#endif // BITERKENNUNG_H
