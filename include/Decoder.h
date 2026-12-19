#ifndef DECODER_H
#define DECODER_H

#include <Arduino.h>
#include "Defines.h"
#include "BitErkennung.h"

void DecoderSetup();                            // Zustände zurücksetzen
bool DCCPaket();                                // alle wartenden Pakete abarbeiten, true = mind. 1 gültiges Paket
void PaketVerarbeiten(const DccPaket& paket);   // ein Paket auswerten
void Funktion();                                // Funktionen F0..F3 auf die Ausgänge schalten
void SignalTimeoutPruefen();                    // CV11: bei Signalverlust anhalten
void DiagModus(uint8_t modus, uint32_t flanken, uint32_t einsBits); // Moduswahl in die Mitschrift schreiben
bool FunktionZustand(uint8_t nr);               // Zustand von F0..F28
uint16_t AktuelleAdresse();                     // Adresse, auf die der Decoder gerade hört

#endif // DECODER_H
