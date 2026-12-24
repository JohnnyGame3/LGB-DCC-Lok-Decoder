#include <Arduino.h>
#include "OutputVerarbeitung.h"
#include "Defines.h"
#include "CV.h"
#include "Decoder.h"
#include "driver/mcpwm.h"

// ======================== Pinout ========================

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
    cfg.frequency    = CVLesen(CV_PWM_FREQUENZ) * 100UL;   // CV9, Standard 200 = 20 kHz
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

bool MotorSteht()
{
    return aktDuty <= 0 && zielDuty <= 0;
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

// Die Servos laufen über LEDC: neue Werte werden dort erst am Ende der 20-ms-Periode übernommen,
// dadurch gibt es beim Ein- und Ausschalten keine abgeschnittenen Impulse (die lassen Servos zucken).
static const int SERVO_PIN[2] = { GP9, GP10 };
static const int SERVO_BITS = 14;                   // 20000 µs / 16384 = 1,2 µs Auflösung
#if ESP_ARDUINO_VERSION_MAJOR < 3
static const int SERVO_KANAL[2] = { 0, 1 };
#endif

static void ServoDuty(int nr, uint32_t duty)
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(SERVO_PIN[nr], duty);
#else
    ledcWrite(SERVO_KANAL[nr], duty);
#endif
}

static float PositionUs(int nr, bool an)
{
    uint16_t cv = (nr == 0) ? (an ? CV_SERVO1_AN : CV_SERVO1_AUS)
                            : (an ? CV_SERVO2_AN : CV_SERVO2_AUS);
    return CVLesen(cv) * 10.0f;
}

static void ServoPuls(int nr, float us)
{
    ServoDuty(nr, (uint32_t)(us * (1 << SERVO_BITS) / 20000.0f + 0.5f));
}

static void ServoAus(int nr)
{
    ServoDuty(nr, 0);
}

void ServoSetup()
{
    for (int nr = 0; nr < 2; nr++)
    {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
        ledcAttach(SERVO_PIN[nr], PWM_FREQUENCY_SERVO, SERVO_BITS);
#else
        ledcSetup(SERVO_KANAL[nr], PWM_FREQUENCY_SERVO, SERVO_BITS);
        ledcAttachPin(SERVO_PIN[nr], SERVO_KANAL[nr]);
#endif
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

        // Positions-CV (50..53) geändert? Dann sofort anfahren, ohne erst die Taste umzuschalten
        float soll = PositionUs(nr, s.zielAn);
        if (soll != s.zielUs)
        {
            s.zielUs = soll;
            if (!s.aktiv) { ServoPuls(nr, s.istUs); s.aktiv = true; }
        }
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

// Schaltet alle Ausgänge nach CV70..CV79. analog = true: ohne DCC gelten F0 und F1 als "an".
void AusgaengeSchalten(bool analog)
{
    static const int PINS[ANZAHL_AUSGAENGE] = { LV, LH, LZ, ZF1, ZF2, ZF3, ZF4, GP8, GP9, GP10 };

    for (uint8_t i = 0; i < ANZAHL_AUSGAENGE; i++)
    {
        uint8_t wert = CVLesen(CV_AUSGANG + i);
        uint8_t f = wert & 31;                              // Funktionsnummer
        bool an = wert != AUS && (analog ? f <= 1 : FunktionZustand(f));
        if ((wert & VOR)   && !LichtVorwaerts()) an = false;
        if ((wert & RUECK) &&  LichtVorwaerts()) an = false;

        if (SERVOS && (PINS[i] == GP9 || PINS[i] == GP10))
        {
            // Servo erst bewegen, wenn für diese Funktion wirklich ein Befehl kam
            if (!analog && wert != AUS && FunktionBekannt(f)) ServoZiel(PINS[i] == GP9 ? 0 : 1, an);
        }
        else digitalWrite(PINS[i], an ? HIGH : LOW);
    }
}
