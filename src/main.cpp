#include "DCCDecode.h"
#include "OTA.h"
#include "FunkEmpfang.h"

void setup()
{
    // DCC-Empfang so früh wie möglich starten: Pakete, die schon während des Hochfahrens kommen,
    // landen in der Warteschlange und gehen nicht verloren (wichtig beim Programmieren).
    pinMode(DCC_PIN, INPUT);
    SetupDcc();

    PinStandards();     // ALLE Ausgänge sofort auf LOW (auch Servo-Pins)
    CVSetup();          // CVs aus dem Flash laden

    // CV99 = 42 wurde geschrieben: nicht fahren, sondern Firmware per WLAN aktualisieren
    if (SpeicherLesen("ota", 0))
    {
        SpeicherSchreiben("ota", 0);
        OtaModus();     // kehrt nie zurück (endet mit Neustart)
    }

    SetupHBridge();
    if (SERVOS) ServoSetup();   // startet ohne Impulse, Position kommt aus dem Flash
    DecoderSetup();
    if (CVLesen(CV_FUNK)) FunkEmpfangStart(CVLesen(CV_FUNK_KANAL));
    ModusStart();       // Erkennungsfenster Digital/Analog starten
}

void loop()
{
    bool gueltig = DCCPaket();      // wartende Pakete abarbeiten (blockiert nie)
    ModusPruefen(gueltig);
    if (CVLesen(CV_FUNK)) FunkEmpfangStart(CVLesen(CV_FUNK_KANAL));   // falls gerade per CV eingeschaltet

    if (NeustartAngefordert())      // z.B. nach CV99 = 42
    {
        delay(300);                 // Zeit für die Quittung im Service-Mode
        ESP.restart();
    }

    switch (betriebsmodus)
    {
        case MODUS_DIGITAL:
            SignalTimeoutPruefen();
            MotorTick();            // Anfahr-/Bremskurve und H-Brücke
            Funktion();             // Licht, Zusatzfunktionen, Servos
            break;
        case MODUS_ANALOG:
            AnalogSteuerung();
            MotorTick();            // sanftes Hochfahren auch im Analogbetrieb
            break;
        default:
            break;                  // Modus noch unbekannt: Motor bleibt aus
    }
    ServoTick();
}
