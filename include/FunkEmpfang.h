#ifndef FUNKEMPFANG_H
#define FUNKEMPFANG_H

#include <Arduino.h>
#include "BitErkennung.h"

// DCC-Pakete, die die Zentrale zusätzlich per ESP-NOW sendet (0xDC 0xC1 <Länge> <Bytes inkl. Prüfbyte>)
// CV lesen/schreiben per Funk (mit Antwort):
//   Anfrage 0xDC 0xC2 <Adr H> <Adr L> <Nr> <Befehl> <n> n x [CV low, CV high, Wert, Maske]
//   Antwort 0xDC 0xC3 <Adr H> <Adr L> <Nr> <Befehl> <n> n x [CV low, CV high, Wert, ok]
//   Befehl: 1 = lesen, 2 = schreiben, 3 = alle lesen
void FunkTick();                            // Funk ein-/ausschalten und CV-Anfragen beantworten
bool FunkPaketHolen(DccPaket& paket);

#endif