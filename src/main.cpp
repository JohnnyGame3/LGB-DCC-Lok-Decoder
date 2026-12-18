#include "DCCDecode.h"

void setup() 
{
    PinStandards();     // ALLE Ausgänge sofort auf LOW (auch Servo-Pins)
    CVSetup();          // CVs aus dem Flash laden
  SetupHBridge();
    if (SERVOS) ServoSetup();   // startet ohne Impulse, Position kommt aus dem Flash
    DecoderSetup();

    SetupDcc();         // DCC-Interrupt starten
    ModusStart();       // Erkennungsfenster Digital/Analog starten
}

void loop() 
{ 
    bool gueltig = DCCPaket();      // wartende Pakete abarbeiten (blockiert nie)
    ModusPruefen(gueltig);

    switch (betriebsmodus)
    {
        case MODUS_DIGITAL:
            SignalTimeoutPruefen();
            MotorTick();            // Anfahr-/Bremskurve und H-Brücke
            Funktion();             // Licht, Zusatzfunktionen, Servos
            break;
        case MODUS_ANALOG:
            AnalogSteuerung();
            break;
        default:
            break;                  // Modus noch unbekannt: Motor bleibt aus
    }
    ServoTick();
}
