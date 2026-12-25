#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "FunkEmpfang.h"
#include "Defines.h"
#include "CV.h"
#include "Reichweite.h"
#include "Decoder.h"

static QueueHandle_t warteschlange = nullptr;

static const unsigned long FUNK_ZEIT_MS = 10UL * 60UL * 1000UL;   // so lange nach der letzten Anfrage bleibt der Funk an
static const uint8_t ALLE[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static const uint8_t CV_MAX = 60;                                  // passt in eine ESP-NOW-Nachricht

struct Anfrage { uint8_t laenge; uint8_t daten[250]; };
static QueueHandle_t anfragen = nullptr;

static bool laeuft = false;
static uint8_t kanalJetzt = 0;
static uint8_t tempKanal = 0;               // per CV98 angefordert, 0 = nicht aktiv
static bool nurTemp = false;                // Funk nur wegen CV98 gestartet
static unsigned long tempSeit = 0;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void empfangen(const esp_now_recv_info_t*, const uint8_t* m, int len)
#else
static void empfangen(const uint8_t*, const uint8_t* m, int len)
#endif
{
    if (len >= 7 && len <= 250 && m[0] == 0xDC && m[1] == 0xC2)    // CV-Anfrage
    {
        static Anfrage a;
        a.laenge = len;
        memcpy(a.daten, m, len);
        xQueueSend(anfragen, &a, 0);
        return;
    }
    if (len < 6 || m[0] != 0xDC || m[1] != 0xC1 || m[2] != len - 3 || m[2] > DCC_MAX_BYTES) return;
    uint8_t x = 0;
    for (int i = 3; i < len; i++) x ^= m[i];
    if (x != 0) return;                                     // Prüfbyte falsch

    DccPaket p;
    p.laenge = m[2];
    memcpy(p.daten, m + 3, p.laenge);
    xQueueSend(warteschlange, &p, 0);
}

static void Start(uint8_t kanal)
{
    if (!warteschlange)
    {
        warteschlange = xQueueCreate(8, sizeof(DccPaket));
        anfragen = xQueueCreate(2, sizeof(Anfrage));
    }
    WiFi.mode(WIFI_STA);
    ReichweiteProtokoll();
    esp_wifi_set_channel(kanal, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_ps(WIFI_PS_NONE);                          // sonst werden Broadcasts verpasst
    if (esp_now_init() != ESP_OK) return;
    esp_now_register_recv_cb(empfangen);
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, ALLE, 6);
    peer.ifidx = WIFI_IF_STA;
    esp_now_add_peer(&peer);
    ReichweiteRate(ALLE);
    laeuft = true;
    kanalJetzt = kanal;
}

static void Stopp()
{
    esp_now_deinit();
    WiFi.mode(WIFI_OFF);
    laeuft = false;
}

static void Beantworten(const Anfrage& a)
{
    static uint8_t antwort[250];
    static uint8_t antwortLaenge = 0;
    static uint8_t letzte[5];                               // Adresse, Nummer, Befehl

    const uint8_t* m = a.daten;
    uint16_t adr = (uint16_t)((m[2] << 8) | m[3]);
    uint8_t befehl = m[5], n = m[6];

    // Wiederholung derselben Anfrage: nur die Antwort erneut senden. Wichtig, wenn gerade die Adresse geändert wurde.
    if (antwortLaenge && memcmp(letzte, m + 2, 4) == 0 && befehl == 2)
    {
        esp_now_send(ALLE, antwort, antwortLaenge);
        return;
    }
    if (adr != AktuelleAdresse()) return;
    if (befehl < 1 || befehl > 3 || n > CV_MAX || (befehl != 3 && a.laenge < 7 + 4 * n)) return;

    memcpy(antwort, m, 6);
    antwort[1] = 0xC3;
    uint8_t anzahl = 0;
    for (int i = 0; anzahl < CV_MAX; i++)
    {
        uint16_t cv;
        bool ok = true;
        if (befehl == 3)
        {
            cv = CVNummer(i);
            if (!cv) break;
        }
        else
        {
            if (i >= n) break;
            const uint8_t* e = m + 7 + 4 * i;
            cv = (uint16_t)(e[0] | (e[1] << 8));
            if (befehl == 2) ok = CVSchreiben(cv, (uint8_t)((CVLesen(cv) & ~e[3]) | (e[2] & e[3])));
            else             ok = CVGueltig(cv);
        }
        uint8_t* z = antwort + 7 + 4 * anzahl++;
        z[0] = cv & 0xFF;
        z[1] = cv >> 8;
        z[2] = CVLesen(cv);
        z[3] = ok ? 1 : 0;
    }
    antwort[6] = anzahl;
    antwortLaenge = 7 + 4 * anzahl;
    memcpy(letzte, m + 2, 4);
    esp_now_send(ALLE, antwort, antwortLaenge);
}

void FunkTick()
{
    uint8_t k = FunkAnforderung();
    if (k) { tempKanal = k; tempSeit = millis(); }
    if (tempKanal && millis() - tempSeit > FUNK_ZEIT_MS)    // Zeit abgelaufen
    {
        tempKanal = 0;
        if (laeuft && nurTemp) Stopp();
        else if (laeuft && CVLesen(CV_FUNK)) { Stopp(); }    // gleich wieder auf dem Kanal aus CV61 starten
    }

    if (tempKanal)
    {
        if (!laeuft) { nurTemp = true; Start(tempKanal); }
        else if (kanalJetzt != tempKanal) { esp_wifi_set_channel(tempKanal, WIFI_SECOND_CHAN_NONE); kanalJetzt = tempKanal; }
    }
    else if (!laeuft && CVLesen(CV_FUNK))
    {
        nurTemp = false;
        Start(CVLesen(CV_FUNK_KANAL));
    }

    static Anfrage a;
    if (laeuft && xQueueReceive(anfragen, &a, 0) == pdTRUE)
    {
        if (tempKanal) tempSeit = millis();
        Beantworten(a);
    }
}

bool FunkPaketHolen(DccPaket& paket)
{
    return warteschlange && xQueueReceive(warteschlange, &paket, 0) == pdTRUE;
}
