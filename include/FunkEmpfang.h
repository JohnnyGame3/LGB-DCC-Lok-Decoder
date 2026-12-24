#ifndef FUNKEMPFANG_H
#define FUNKEMPFANG_H

#include <Arduino.h>
#include "BitErkennung.h"

// DCC-Pakete, die die Zentrale zusätzlich per ESP-NOW sendet (0xDC 0xC1 <Länge> <Bytes inkl. Prüfbyte>)
void FunkEmpfangStart(uint8_t kanal);      // mehrfacher Aufruf ist harmlos
bool FunkPaketHolen(DccPaket& paket);

#endif
