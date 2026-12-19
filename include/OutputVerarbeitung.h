#ifndef OUTPUTVERARBEITUNG_H
#define OUTPUTVERARBEITUNG_H

#include <Arduino.h>

void PinStandards();    // Pins setzen, alle Ausgänge (auch Servo-Pins) sofort auf LOW
void SetupHBridge();    // MCPWM für die H-Brücke
void ServoSetup();      // MCPWM für die Servos (startet OHNE Impulse)

// --- Motor ---
void MotorZiel(float dutyProzent, bool vorwaerts);  // Sollwert, die Kurve (CV3/CV4) wird in MotorTick() abgefahren
void MotorNotHalt();                                // sofort stehen bleiben
void MotorDirekt(float dutyProzent, bool vorwaerts);// ohne Kurve (Analogbetrieb)
void MotorTick();                                   // regelmäßig aus loop() aufrufen
void MotorAckImpuls();                              // 6 ms Stromimpuls als Quittung im Service-Mode
bool MotorSteht();                                  // Motor steht (Ist und Soll = 0)
bool LichtVorwaerts();                              // aktuelle Fahrtrichtung für die Lichtumschaltung

// --- Servos ---
void ServoZiel(uint8_t nr, bool an);                // nr 0 = Servo 1, 1 = Servo 2
void ServoTick();

// --- Funktionen ---
void F0Schalten(bool zustand);  // Licht (richtungsabhängig)
void F1Schalten(bool zustand);  // Zusatzleuchte / Steckdose hinten
void F2Schalten(bool zustand);  // Servo 1 bzw. Ausgang ZF2
void F3Schalten(bool zustand);  // Servo 2 bzw. Ausgang ZF3

#endif // OUTPUTVERARBEITUNG_H
