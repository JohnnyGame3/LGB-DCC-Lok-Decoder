#include "BitErkennung.h"
#include "driver/gpio.h"
#include "esp_timer.h"

// Alles, was vom Interrupt benutzt wird, liegt im IRAM (IRAM_ATTR). Sonst stürzt der ESP32 ab,
// sobald gleichzeitig in den Flash geschrieben wird (CV-Programmierung!).

static DccPaket          warteschlange[DCC_QUEUE_GROESSE];
static volatile uint8_t  qKopf = 0;       // hier schreibt der Interrupt
static volatile uint8_t  qSchwanz = 0;    // hier liest loop()
static volatile uint32_t flankenZaehler = 0;
static volatile uint32_t einsBitSumme = 0;    // wie viele Pulse hatten 1-Bit-Länge (typisch für DCC)

static uint32_t startUs = 0;              // Zeitpunkt der steigenden Flanke

enum EmpfangsZustand : uint8_t { PRAEAMBEL, DATENBITS, TRENNBIT };
static uint8_t zustand     = PRAEAMBEL;
static uint8_t einsZaehler = 0;
static uint8_t bitZaehler  = 0;
static uint8_t aktuellesByte = 0;
static uint8_t byteZaehler = 0;
static uint8_t puffer[DCC_MAX_BYTES];

static void IRAM_ATTR EmpfangZuruecksetzen()
{
    zustand = PRAEAMBEL;
    einsZaehler = 0;
}

static void IRAM_ATTR PaketAbschliessen()
{
    if (byteZaehler < 3) return;                 // mind. Adresse + Befehl + Prüfbyte
    uint8_t pruef = 0;
    for (uint8_t i = 0; i < byteZaehler; i++) pruef ^= puffer[i];
    if (pruef != 0) return;                      // Prüfsumme falsch

    uint8_t naechster = (uint8_t)((qKopf + 1) % DCC_QUEUE_GROESSE);
    if (naechster == qSchwanz) return;           // Warteschlange voll -> Paket verwerfen

    DccPaket& ziel = warteschlange[qKopf];
    ziel.laenge = byteZaehler;
    for (uint8_t i = 0; i < byteZaehler; i++) ziel.daten[i] = puffer[i];
    qKopf = naechster;
}

// bit: 0 oder 1, alles andere = ungültiger Puls
static void IRAM_ATTR BitVerarbeiten(int bit)
{
    if (bit < 0) { EmpfangZuruecksetzen(); return; }

    switch (zustand)
    {
        case PRAEAMBEL:
            if (bit == 1)
            {
                if (einsZaehler < 255) einsZaehler++;
            }
            else
            {
                if (einsZaehler >= PRAEAMBEL_MIN_BITS)   // genug Einsen + eine 0 = Paketstart
                {
                    zustand = DATENBITS;
                    bitZaehler = 0;
                    aktuellesByte = 0;
                    byteZaehler = 0;
                }
                einsZaehler = 0;
            }
            break;

        case DATENBITS:
            aktuellesByte = (uint8_t)((aktuellesByte << 1) | bit);
            if (++bitZaehler == 8)
            {
                puffer[byteZaehler++] = aktuellesByte;
                bitZaehler = 0;
                aktuellesByte = 0;
                zustand = TRENNBIT;
            }
            break;

        case TRENNBIT:
            if (bit == 0)                       // 0 = es folgt noch ein Byte
            {
                if (byteZaehler >= DCC_MAX_BYTES) EmpfangZuruecksetzen();
                else zustand = DATENBITS;
            }
            else                                // 1 = Paketende (gleichzeitig erstes Bit der nächsten Präambel)
            {
                PaketAbschliessen();
                zustand = PRAEAMBEL;
                einsZaehler = 1;
            }
            break;
    }
}

void IRAM_ATTR DccFlanke(bool pegel, uint32_t jetztUs)
{
    flankenZaehler = flankenZaehler + 1;
    if (pegel)
    {
        startUs = jetztUs;                      // steigende Flanke
    }
    else
    {
        uint32_t dauer = jetztUs - startUs;     // fallende Flanke: Länge der HIGH-Phase
        if      (dauer >= EINS_BIT_MIN && dauer <= EINS_BIT_MAX) { einsBitSumme = einsBitSumme + 1; BitVerarbeiten(1); }
        else if (dauer >= NULL_BIT_MIN && dauer <= NULL_BIT_MAX) BitVerarbeiten(0);
        else                                                      BitVerarbeiten(-1);
    }
}

void IRAM_ATTR ErkenneDccSignal()
{
    DccFlanke(gpio_get_level((gpio_num_t)DCC_PIN) != 0, (uint32_t)esp_timer_get_time());
}

void SetupDcc()
{
    attachInterrupt(DCC_PIN, ErkenneDccSignal, CHANGE);
}

bool PaketHolen(DccPaket& paket)
{
    if (qSchwanz == qKopf) return false;
    paket = warteschlange[qSchwanz];
    qSchwanz = (uint8_t)((qSchwanz + 1) % DCC_QUEUE_GROESSE);
    return true;
}

uint32_t FlankenAbholen()
{
    uint32_t z = flankenZaehler;
    flankenZaehler = 0;
    return z;
}

uint32_t EinsBitsAbholen()
{
    uint32_t z = einsBitSumme;
    einsBitSumme = 0;
    return z;
}
