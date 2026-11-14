#include <math.h>
#include "eduboard2.h"
#include "packet.h"
#include "qam4.h"

#define TAG "QAM4"

// Analog-Timing und Pegel wie beim Vorgaenger, damit dessen Hardware unveraendert passt
#define SAMPLES_PER_PERIOD  CONFIG_DAC_STREAMING_BUFFERSIZE  // 64 Samples @ 10 kHz -> 156.25 Hz
#define PERIODS_PER_SYMBOL  2                                // -> 12.8 ms pro Symbol
#define DAC_OFFSET          88      // DC-Mittellage, 88 LSB * 16 mV = 1.41 V
#define DAC_AMP             33      // pro Achse, ergibt ca. 1.5 Vpp Gesamtsignal

#define SYM_IDLE            0x0     // Ruhetraeger = Symbol 00
#define DATA_SYMBOLS        (PACKET_BITS / 2)   // 18

// Gray-Mapping: Index = Bitpaar -> I/Q
static const int8_t mapI[4] = { +1, -1, +1, -1 };   // 00, 01, 10, 11
static const int8_t mapQ[4] = { +1, +1, -1, -1 };

// Barker-7 als Praeambel: +1 -> Symbol 00, -1 -> Symbol 11
static const uint8_t preamble[] = { 0x3, 0x3, 0x3, 0x0, 0x0, 0x3, 0x0 };

// Fertige DAC-Wellenform (eine Traegerperiode) pro Symbol
static uint8_t symTab[4][SAMPLES_PER_PERIOD];

static void send_symbol(uint8_t sym)
{
    // DAC A und DAC B geben dasselbe Signal aus.
    // dac_load_stream_data() blockiert bei voller Queue und gibt so den Sendetakt vor.
    for (int p = 0; p < PERIODS_PER_SYMBOL; p++) {
        dac_load_stream_data(symTab[sym], symTab[sym]);
    }
}

void qam4_init(void)
{
    for (int s = 0; s < 4; s++) {
        for (int n = 0; n < SAMPLES_PER_PERIOD; n++) {
            float w = 2.0f * (float)M_PI * n / SAMPLES_PER_PERIOD;
            float v = mapI[s] * cosf(w) + mapQ[s] * sinf(w);
            symTab[s][n] = (uint8_t)(DAC_OFFSET + lroundf(DAC_AMP * v));
        }
    }

    dac_set_config(DAC_A, DAC_GAIN_2, true);
    dac_set_config(DAC_B, DAC_GAIN_2, true);
    dac_update();

    // Ruhetraeger starten, der DAC-Treiber spielt den letzten Puffer endlos weiter
    send_symbol(SYM_IDLE);
    ESP_LOGI(TAG, "Modulator bereit: Traeger 156.25 Hz, 12.8 ms pro Symbol");
}

void qam4_send_packet(uint64_t packet)
{
    uint8_t sym[DATA_SYMBOLS];
    for (int k = 0; k < DATA_SYMBOLS; k++) {
        sym[k] = (packet >> (PACKET_BITS - 2 - 2 * k)) & 0x3;   // hoechstwertiges Bitpaar zuerst
    }

#ifdef QAM_TEST_FIXED_PACKET
    // Ausgabe vor dem Senden, damit das Logging den Sendetakt nicht stoert
    for (int k = 0; k < DATA_SYMBOLS; k++) {
        ESP_LOGI(TAG, "Symbol %2d: Bits %d%d  I=%+d  Q=%+d",
                 k, (sym[k] >> 1) & 1, sym[k] & 1, mapI[sym[k]], mapQ[sym[k]]);
    }
#endif

    for (int k = 0; k < sizeof(preamble); k++) {
        send_symbol(preamble[k]);
    }
    for (int k = 0; k < DATA_SYMBOLS; k++) {
        send_symbol(sym[k]);
    }
    send_symbol(SYM_IDLE);  // danach laeuft der Ruhetraeger weiter
}
