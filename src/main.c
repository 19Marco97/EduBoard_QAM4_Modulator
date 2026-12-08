/********************************************************************************************* */
//    EduBoard QAM4-Modulator (Sender)
//    Juventus Technikerschule
//
//    Liest periodisch (QAM_SEND_PERIOD_MS) die Temperatur des TMP112, packt sie in das 36-Bit-Paket
//    (START | DATA | CHECK, Gray Code) und sendet es QAM4-moduliert ueber den DAC (MCP4802).
//    DAC A und DAC B geben dasselbe Signal aus. Zwischen den Paketen laeuft der Ruhetraeger.
//    Ausgang laut Config-Kommentar mit JP14/JP15 auf GPIOX0/GPIOX1 (IO6/IO7) - am Board pruefen!
/********************************************************************************************* */
#include <math.h>
#include "eduboard2.h"
#include "packet.h"
#include "qam4.h"

#define TAG "MAIN"

// Sendeperiode: QAM_SEND_PERIOD_MS in eduboard2_config.h
#define TEST_RAW12          0x190   // Testmodus: 25.0 C

static void sender_task(void *param)
{
    TickType_t lastWake = xTaskGetTickCount();
    uint8_t led = 0;

    for (;;) {
#ifdef QAM_TEST_FIXED_PACKET
        uint16_t raw12 = TEST_RAW12;
        float temperature = (int16_t)(raw12 << 4) / 16 * 0.0625f;
#else
        float temperature; //= tmp112_get_value();
        uint16_t raw12; // = (uint16_t)((int16_t)lroundf(temperature / 0.0625f)) & 0x0FFF;
        tmp112_get_raw_value (&raw12, &temperature);
#endif

        uint64_t packet = packet_build(raw12);

        ESP_LOGI(TAG, "Temperatur %.4f C  Rohwert 0x%03X  Paket (Gray) %03X/%03X/%03X",
                 temperature, raw12,
                 (unsigned)((packet >> 24) & 0xFFF),
                 (unsigned)((packet >> 12) & 0xFFF),
                 (unsigned)(packet & 0xFFF));

        led_set(LED0, led ^= 1);    // blinkt bei jedem Paket
        qam4_send_packet(packet);

        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(QAM_SEND_PERIOD_MS));
    }
}

void app_main()
{
    eduboard2_init();
    qam4_init();
    xTaskCreate(sender_task, "sender", 4096, NULL, 5, NULL);
}
