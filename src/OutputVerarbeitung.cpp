#include <Arduino.h>
#include "OutputVerarbeitung.h"
#include "Defines.h"
#include "CV.h"
#include "driver/mcpwm.h"

// ======================== Pinout ========================

// Pins werden gesetzt und die Mosfet pins grundlegent auf Low gestellt
void PinStandards()
{
    pinMode(DCC_PIN, INPUT);

    // Motor- und Servo-Pins sofort auf LOW, damit nichts "schwebt" (Servos zucken sonst beim Einschalten)
    const int sicherLow[] = { IN1_PIN, IN2_PIN, GP8, GP9, GP10 };
    for (int pin : sicherLow)
    {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
    }

    // Mosfet-Ausgänge (ZF3 = 1 ... LZ = 7) auf LOW
    for (int i = ZF3; i <= LZ; i++)
    {
        pinMode(i, OUTPUT);
        digitalWrite(i, LOW);
    }
}

// ======================== PWM Setup ========================

void SetupHBridge() 
{
    mcpwm_gpio_init(MCPWM_UNIT_0, MCPWM1A, IN1_PIN);
    mcpwm_gpio_init(MCPWM_UNIT_0, MCPWM1B, IN2_PIN);

    mcpwm_config_t cfg = {};            // {} = ALLES auf 0 (vorher waren Felder uninitialisiert)
    cfg.frequency    = PWM_FREQUENCY;
    cfg.cmpr_a       = 0;
    cfg.cmpr_b       = 0;
    cfg.counter_mode = MCPWM_UP_COUNTER;
    cfg.duty_mode    = MCPWM_DUTY_MODE_0;
    mcpwm_init(MCPWM_UNIT_0, MCPWM_TIMER_1, &cfg);
}

// ======================== Motor ========================

static float aktDuty = 0;      // tatsächlich ausgegebene PWM in %
static float zielDuty = 0;     // gewünschte PWM in %
static bool  aktVor = true;    // aktuelle Richtung der Brücke
static bool  zielVor = true;   // gewünschte Richtung

static void MotorAusgabe()
{
    float d = (aktDuty > 0) ? aktDuty : 0;
    if (aktVor)
    {
        mcpwm_set_duty(MCPWM_UNIT_0, MCPWM_TIMER_1, MCPWM_OPR_B, 0);
        mcpwm_set_duty(MCPWM_UNIT_0, MCPWM_TIMER_1, MCPWM_OPR_A, d);
    }
    else
    {
        mcpwm_set_duty(MCPWM_UNIT_0, MCPWM_TIMER_1, MCPWM_OPR_A, 0);
        mcpwm_set_duty(MCPWM_UNIT_0, MCPWM_TIMER_1, MCPWM_OPR_B, d);
    }
}

// Prozent PWM pro Tick, damit die Zeit von 0 auf 100 % = cv * 0,896 s ist (NMRA-Konvention)
static float SchrittProTick(uint8_t cv)
{
    if (cv == 0) return 100.0f;
    return 100.0f * MOTOR_TICK_MS / (cv * 896.0f);
}

void MotorZiel(float dutyProzent, bool vorwaerts)
{
    if (dutyProzent < 0) dutyProzent = 0;
    if (dutyProzent > 100) dutyProzent = 100;
    zielDuty = dutyProzent;
    zielVor = vorwaerts;
}

void MotorNotHalt()
{
    zielDuty = 0;
    aktDuty = 0;
    MotorAusgabe();
}

void MotorDirekt(float dutyProzent, bool vorwaerts)
{
    if (dutyProzent == aktDuty && vorwaerts == aktVor && dutyProzent == zielDuty) return;
    zielDuty = aktDuty = dutyProzent;
    zielVor = aktVor = vorwaerts;
    MotorAusgabe();
}

void MotorTick()
{
    static unsigned long letzter = 0;
    unsigned long jetzt = millis();
    if (jetzt - letzter < MOTOR_TICK_MS) return;
    letzter = jetzt;

    float vstart = CVLesen(CV_VSTART) * 100.0f / 255.0f;
    float beschl = SchrittProTick(CVLesen(CV_BESCHLEUNIGUNG));
    float bremse = SchrittProTick(CVLesen(CV_BREMSZEIT));

    // Bei Richtungswechsel erst bis zum Stillstand bremsen, dann umschalten
    float ziel = zielDuty;
    if (zielVor != aktVor)
    {
        if (aktDuty > 0) ziel = 0;
        else aktVor = zielVor;
    }

    if (ziel > aktDuty)
    {
        if (aktDuty < vstart) aktDuty = vstart;     // unter Vstart dreht der Motor eh nicht -> direkt dorthin springen
        aktDuty += beschl;
        if (aktDuty > ziel) aktDuty = ziel;
    }
    else if (ziel < aktDuty)
    {
        aktDuty -= bremse;
        if (aktDuty <= ziel) aktDuty = ziel;
        if (ziel == 0 && aktDuty < vstart) aktDuty = 0;
    }

    MotorAusgabe();
}

void MotorAckImpuls()
                {
                    mcpwm_set_duty(MCPWM_UNIT_0, MCPWM_TIMER_1, MCPWM_OPR_B, 0);
    mcpwm_set_duty(MCPWM_UNIT_0, MCPWM_TIMER_1, MCPWM_OPR_A, 100.0f);
    delayMicroseconds(6000);                // NMRA: mind. 60 mA für 6 ms (+/- 1 ms)
    MotorAusgabe();                         // zurück auf den vorherigen Zustand (Stillstand)
}

bool LichtVorwaerts()
{
    return aktVor;
}

// ======================== Servos ========================
//
// Warum das die Lösung für das "Servos fahren beim Start voll auf und zu" ist:
//  1. Beim Start kommen KEINE Impulse. Der Servo bleibt, wo er ist.
//  2. Die letzte Position steht im Flash. Wird später derselbe Zustand befohlen, passiert nichts.
//  3. Erst bei einer echten Änderung wird das Signal eingeschaltet - und zwar ab der bekannten
//     Position, langsam bis zum Ziel. Danach wird das Signal wieder abgeschaltet (kein Brummen/Zittern).

struct ServoDaten
{
    float istUs;                 // aktuelle Pulsbreite
    float zielUs;                // Zielpulsbreite
    bool  zielAn;                // gewünschter Zustand
    bool  gespeichertAn;         // Zustand, der im Flash steht
    bool  aktiv;                 // Signal eingeschaltet?
    unsigned long fertigMs;      // Zeitpunkt, zu dem das Ziel erreicht wurde
};

static ServoDaten servo[2];
static const char* SERVO_KEY[2] = { "sv0", "sv1" };
static const mcpwm_operator_t SERVO_OPR[2] = { MCPWM_OPR_A, MCPWM_OPR_B };

static float PositionUs(int nr, bool an)
{
    uint16_t cv = (nr == 0) ? (an ? CV_SERVO1_AN : CV_SERVO1_AUS)
                            : (an ? CV_SERVO2_AN : CV_SERVO2_AUS);
    return CVLesen(cv) * 10.0f;
}

static void ServoPuls(int nr, float us)
{
    // 20 ms Periode -> 1 % Duty = 200 µs
    mcpwm_set_duty(MCPWM_UNIT_1, MCPWM_TIMER_0, SERVO_OPR[nr], us / 200.0f);
    mcpwm_set_duty_type(MCPWM_UNIT_1, MCPWM_TIMER_0, SERVO_OPR[nr], MCPWM_DUTY_MODE_0);
}

static void ServoAus(int nr)
{
    mcpwm_set_signal_low(MCPWM_UNIT_1, MCPWM_TIMER_0, SERVO_OPR[nr]);
}

void ServoSetup()
{
    mcpwm_config_t cfg = {};            // alles 0 (vorher: uninitialisierte Felder = zufällige Servo-Position!)
    cfg.frequency    = PWM_FREQUENCY_SERVO;
    cfg.cmpr_a       = 0;
    cfg.cmpr_b       = 0;
    cfg.counter_mode = MCPWM_UP_COUNTER;
    cfg.duty_mode    = MCPWM_DUTY_MODE_0;
    // EINMAL initialisieren: Servo 1 und 2 teilen sich Timer 0 (vorher zweimal -> 2. Init überschrieb den 1.)
    mcpwm_init(MCPWM_UNIT_1, MCPWM_TIMER_0, &cfg);
    mcpwm_gpio_init(MCPWM_UNIT_1, MCPWM0A, GP9);
    mcpwm_gpio_init(MCPWM_UNIT_1, MCPWM0B, GP10);

    for (int nr = 0; nr < 2; nr++)
    {
        ServoAus(nr);                   // kein Impuls beim Start
        servo[nr].gespeichertAn = SpeicherLesen(SERVO_KEY[nr], 0) != 0;
        servo[nr].zielAn = servo[nr].gespeichertAn;
        servo[nr].istUs  = PositionUs(nr, servo[nr].gespeichertAn);
        servo[nr].zielUs = servo[nr].istUs;
        servo[nr].aktiv  = false;
        servo[nr].fertigMs = 0;
    }
}

void ServoZiel(uint8_t nr, bool an)
{
    if (nr > 1) return;
    ServoDaten& s = servo[nr];
    if (an == s.zielAn) return;         // nichts geändert -> nichts tun

    s.zielAn = an;
    s.zielUs = PositionUs(nr, an);
    if (!s.aktiv)
    {
        ServoPuls(nr, s.istUs);         // zuerst die BEKANNTE Position ausgeben, dann erst bewegen
        s.aktiv = true;
    }
    s.fertigMs = millis();
}

void ServoTick()
{
    static unsigned long letzter = 0;
    unsigned long jetzt = millis();
    if (jetzt - letzter < 20) return;   // 1 Schritt pro Servo-Periode
    letzter = jetzt;

    float schritt = CVLesen(CV_SERVO_SPEED);
    unsigned long abschalten = CVLesen(CV_SERVO_ABSCHALTEN) * 100UL;

    for (int nr = 0; nr < 2; nr++)
    {
        ServoDaten& s = servo[nr];
        if (!s.aktiv) continue;

        if (s.istUs != s.zielUs)
        {
            float diff = s.zielUs - s.istUs;
            if (schritt <= 0 || (diff <= schritt && diff >= -schritt)) s.istUs = s.zielUs;
            else s.istUs += (diff > 0) ? schritt : -schritt;
            ServoPuls(nr, s.istUs);

            if (s.istUs == s.zielUs)    // angekommen
            {
                s.fertigMs = jetzt;
                if (s.zielAn != s.gespeichertAn)    // erst JETZT speichern (bei Reset mitten in der Fahrt wird neu gefahren)
                {
                    SpeicherSchreiben(SERVO_KEY[nr], s.zielAn ? 1 : 0);
                    s.gespeichertAn = s.zielAn;
                }
            }
        }
        else if (abschalten > 0 && jetzt - s.fertigMs >= abschalten)
        {
            ServoAus(nr);
            s.aktiv = false;
        }
    }
}

// ======================== Funktionen ========================

// Licht je nach Fahrtrichtung. LZ (Licht Zusatz) ist immer an, wenn F0 aktiv ist
void F0Schalten(bool zustand)
{
    if (zustand)
    {
        digitalWrite(LZ, HIGH);
        if (!LichtVorwaerts()) { digitalWrite(LH, HIGH); digitalWrite(LV, LOW); }
        else                   { digitalWrite(LV, HIGH); digitalWrite(LH, LOW); }
    }
    else
    {
        digitalWrite(LV, LOW);
        digitalWrite(LH, LOW);
        digitalWrite(LZ, LOW);
    }
}

// Beispiel zum schalten der Rundumleuchte
void F1Schalten(bool zustand)
{
    digitalWrite(ZF1, zustand ? HIGH : LOW);
}



void F2Schalten(bool zustand)
{
    if (SERVOS) ServoZiel(0, zustand);
    else        digitalWrite(ZF2, zustand ? HIGH : LOW);    // vorher fälschlich ZF1
}

void F3Schalten(bool zustand)
{
    if (SERVOS) ServoZiel(1, zustand);
    else        digitalWrite(ZF3, zustand ? HIGH : LOW);    // vorher fälschlich ZF1
}
