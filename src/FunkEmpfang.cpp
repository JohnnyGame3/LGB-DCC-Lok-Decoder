#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "FunkEmpfang.h"
#include "Defines.h"

static QueueHandle_t warteschlange = nullptr;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void empfangen(const esp_now_recv_info_t*, const uint8_t* m, int len)
#else
static void empfangen(const uint8_t*, const uint8_t* m, int len)
#endif
{
    if (len < 6 || m[0] != 0xDC || m[1] != 0xC1 || m[2] != len - 3 || m[2] > DCC_MAX_BYTES) return;
    uint8_t x = 0;
    for (int i = 3; i < len; i++) x ^= m[i];
    if (x != 0) return;                                     // Prüfbyte falsch

    DccPaket p;
    p.laenge = m[2];
    memcpy(p.daten, m + 3, p.laenge);
    xQueueSend(warteschlange, &p, 0);
}

void FunkEmpfangStart(uint8_t kanal)
{
    if (warteschlange) return;
    warteschlange = xQueueCreate(8, sizeof(DccPaket));
    WiFi.mode(WIFI_STA);
    esp_wifi_set_channel(kanal, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_ps(WIFI_PS_NONE);                          // sonst werden Broadcasts verpasst
    if (esp_now_init() == ESP_OK) esp_now_register_recv_cb(empfangen);
}

bool FunkPaketHolen(DccPaket& paket)
{
    return warteschlange && xQueueReceive(warteschlange, &paket, 0) == pdTRUE;
}
