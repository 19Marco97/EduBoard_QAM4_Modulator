#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "eduboard2.h"
#include "packet.h"
#include "qam4.h"

#define TAG "QAM4"

// Alle Parameter (Takt, Traeger, Symboldauer, Roll-off, Amplitude) stehen in eduboard2_config.h
#define SPP             QAM_SAMPLES_PER_PERIOD
#define SPS             QAM_SAMPLES_PER_SYMBOL
#define SPAN            QAM_PULSE_SPAN
#define PULSE_LEN       (SPAN * SPS)

#if (SPP % 4) != 0
    #error "QAM_SAMPLES_PER_PERIOD muss durch 4 teilbar sein (Viertelperioden-Abtastung)"
#endif
#if (SPS % 2) != 0
    #error "QAM_SAMPLES_PER_SYMBOL muss gerade sein (Symbolmitte auf einem Sample)"
#endif

#define SYM_IDLE        0x0                     // Ruhetraeger = Symbol 00
#define DATA_SYMBOLS    (PACKET_BITS / 2)       // 18
#define PREAMBLE_SYMS   7
#define GUARD_SYMS      (SPAN / 2 + 1)          // Ruhe-Ein-/Ausschwingen, erster/letzter Block reiner Ruhetraeger
#define FRAME_SYMBOLS   (GUARD_SYMS + PREAMBLE_SYMS + DATA_SYMBOLS + GUARD_SYMS)
#define FRAME_SAMPLES   (FRAME_SYMBOLS * SPS)

#define Q14             16384                   // Festkomma 1.0

// Gray-Mapping: Index = Bitpaar -> I/Q
static const int8_t mapI[4] = { +1, -1, +1, -1 };   // 00, 01, 10, 11
static const int8_t mapQ[4] = { +1, +1, -1, -1 };

// Barker-7 als Praeambel: +1 -> Symbol 00, -1 -> Symbol 11
static const uint8_t preamble[PREAMBLE_SYMS] = { 0x3, 0x3, 0x3, 0x0, 0x0, 0x3, 0x0 };

static int16_t pulseTab[PULSE_LEN];     // Pulsform (Q14), Mitte bei Index PULSE_LEN/2
static int16_t cosTab[SPP], sinTab[SPP];// Traeger (Q14)
static uint8_t frameSym[FRAME_SYMBOLS]; // Symbole des Rahmens
static uint8_t wave[FRAME_SAMPLES];     // fertige DAC-Wellenform des ganzen Rahmens
static uint8_t idleBlock[SPS];          // ein Symbol Ruhetraeger

// Raised Cosine, t in Symboldauern
static float rc_pulse(float t, float a)
{
    if (fabsf(t) < 1e-6f) return 1.0f;
    float x = (float)M_PI * t;
    float d = 1.0f - (2.0f * a * t) * (2.0f * a * t);
    if (fabsf(d) < 1e-6f) {             // Grenzwert bei t = +-1/(2a)
        return (float)M_PI / 4.0f * sinf(x / (2.0f * a * t)) / (x / (2.0f * a * t));
    }
    return sinf(x) / x * cosf(a * x) / d;
}

// Symbol k des Rahmens, ausserhalb des Rahmens Ruhetraeger
static inline uint8_t sym_at(const uint8_t *sym, int nsym, int k)
{
    return (k >= 0 && k < nsym) ? sym[k] : SYM_IDLE;
}

// Basisband I/Q (Q14) bei Sample n: Summe der Pulse aller beteiligten Symbole.
// Symbol k hat seine Mitte bei Sample k*SPS + SPS/2.
static void baseband(const uint8_t *sym, int nsym, int n, int32_t *I, int32_t *Q)
{
    int32_t si = 0, sq = 0;
    int kFirst = (n + SPS / 2 - PULSE_LEN / 2) / SPS - 1;   // grosszuegig, j wird geprueft
    for (int k = kFirst; k <= kFirst + SPAN + 1; k++) {
        int j = n - k * SPS - SPS / 2 + PULSE_LEN / 2;
        if (j < 0 || j >= PULSE_LEN) continue;
        uint8_t s = sym_at(sym, nsym, k);
        si += mapI[s] * pulseTab[j];
        sq += mapQ[s] * pulseTab[j];
    }
    *I = si;
    *Q = sq;
}

// DAC-Samples n0 .. n0+count-1 berechnen (nur Ganzzahl-Arithmetik)
static void build_samples(uint8_t *dst, const uint8_t *sym, int nsym, int n0, int count)
{
    for (int i = 0; i < count; i++) {
        int n = n0 + i;
        int32_t I, Q;
        baseband(sym, nsym, n, &I, &Q);
        int32_t v = (I * cosTab[n % SPP] + Q * sinTab[n % SPP]) >> 14;  // Q14
        int32_t dac = QAM_DAC_OFFSET + ((QAM_DAC_AMP * v + Q14 / 2) >> 14);
        if (dac < 0) dac = 0;
        if (dac > 255) dac = 255;
        dst[i] = (uint8_t)dac;
    }
}

#ifdef QAM_TEST_FIXED_PACKET
// Wellenform einmal als CSV ausgeben (zum Plotten). I/Q normiert auf +-1.
static void print_wave_csv(void)
{
    printf("CSV_START\n");
    printf("n,t_ms,I,Q,dac\n");
    for (int n = 0; n < FRAME_SAMPLES; n++) {
        int32_t I, Q;
        baseband(frameSym, FRAME_SYMBOLS, n, &I, &Q);
        printf("%d,%.3f,%.4f,%.4f,%d\n", n, n * QAM_SAMPLERATE_US / 1000.0f,
               I / (float)Q14, Q / (float)Q14, wave[n]);
    }
    printf("CSV_END\n");
}
#endif

void qam4_init(void)
{
    // Pulsform: Rechteck oder Raised Cosine
    for (int j = 0; j < PULSE_LEN; j++) {
#ifdef QAM_PULSE_RECT
        pulseTab[j] = Q14;
#else
        float t = (float)(j - PULSE_LEN / 2) / SPS;
        pulseTab[j] = (int16_t)lroundf(Q14 * rc_pulse(t, QAM_RC_ROLLOFF));
#endif
    }
    for (int n = 0; n < SPP; n++) {
        float w = 2.0f * (float)M_PI * n / SPP;
        cosTab[n] = (int16_t)lroundf(Q14 * cosf(w));
        sinTab[n] = (int16_t)lroundf(Q14 * sinf(w));
    }

    // Pegelpruefung: schlimmster Fall |I|,|Q| <= Summe |Puls|, Gesamtspitze <= sqrt(2) * das
    int32_t worst = 0;
    for (int j = 0; j < SPS; j++) {
        int32_t s = 0;
        for (int k = j; k < PULSE_LEN; k += SPS) s += abs(pulseTab[k]);
        if (s > worst) worst = s;
    }
    float peak = QAM_DAC_AMP * 1.41421356f * worst / Q14;
    if (peak > QAM_DAC_PEAK_MAX || QAM_DAC_OFFSET - peak < 0 || QAM_DAC_OFFSET + peak > 255) {
        ESP_LOGE(TAG, "Spitze %.1f LSB zu gross (max %d) - QAM_DAC_AMP verkleinern!", peak, QAM_DAC_PEAK_MAX);
    } else {
        ESP_LOGI(TAG, "Pegel ok: Mittellage %d, Spitze max. +-%.1f LSB", QAM_DAC_OFFSET, peak);
    }

    build_samples(idleBlock, NULL, 0, 0, SPS);

    dac_set_config(DAC_A, DAC_GAIN_2, true);
    dac_set_config(DAC_B, DAC_GAIN_2, true);
    dac_update();

    // Ruhetraeger in beide Treiber-Puffer, er laeuft danach endlos weiter
    dac_load_stream_data(idleBlock, idleBlock);
    dac_load_stream_data(idleBlock, idleBlock);

    ESP_LOGI(TAG, "Modulator bereit (%s): Traeger %.2f Hz, %.2f ms pro Symbol, Rahmen %d Symbole = %.1f ms, %d Byte",
#ifdef QAM_PULSE_RECT
             "Rechteck",
#else
             "Raised Cosine",
#endif
             1e6f / (QAM_SAMPLERATE_US * SPP), SPS * QAM_SAMPLERATE_US / 1000.0f,
             FRAME_SYMBOLS, FRAME_SAMPLES * QAM_SAMPLERATE_US / 1000.0f, FRAME_SAMPLES);
}

void qam4_send_packet(uint64_t packet)
{
    // Rahmen: [Ruhe] [Praeambel] [18 Datensymbole, hoechstwertiges Bitpaar zuerst] [Ruhe]
    int k = 0;
    for (int i = 0; i < GUARD_SYMS; i++)    frameSym[k++] = SYM_IDLE;
    for (int i = 0; i < PREAMBLE_SYMS; i++) frameSym[k++] = preamble[i];
    for (int i = 0; i < DATA_SYMBOLS; i++)  frameSym[k++] = (packet >> (PACKET_BITS - 2 - 2 * i)) & 0x3;
    for (int i = 0; i < GUARD_SYMS; i++)    frameSym[k++] = SYM_IDLE;

    // Ganze Wellenform vorberechnen, waehrenddessen laeuft der Ruhetraeger
    build_samples(wave, frameSym, FRAME_SYMBOLS, 0, FRAME_SAMPLES);

#ifdef QAM_TEST_FIXED_PACKET
    // Ausgabe vor dem Senden, damit das Logging den Sendetakt nicht stoert
    for (int i = 0; i < DATA_SYMBOLS; i++) {
        uint8_t s = frameSym[GUARD_SYMS + PREAMBLE_SYMS + i];
        ESP_LOGI(TAG, "Symbol %2d: Bits %d%d  I=%+d  Q=%+d",
                 i, (s >> 1) & 1, s & 1, mapI[s], mapQ[s]);
    }
    static bool csvDone = false;
    if (!csvDone) {
        print_wave_csv();
        csvDone = true;
    }
#endif

    // Blockweise (1 Block = 1 Symbol) an den Treiber. DAC A und B geben dasselbe aus.
    // dac_load_stream_data() blockiert bei voller Queue und gibt so den Sendetakt vor.
    for (int b = 0; b < FRAME_SYMBOLS; b++) {
        dac_load_stream_data(&wave[b * SPS], &wave[b * SPS]);
    }
    // Der Treiber wechselt bei leerer Queue weiter zwischen seinen zwei Puffern:
    // beide muessen Ruhetraeger enthalten (letzter Rahmenblock + dieser Block).
    dac_load_stream_data(idleBlock, idleBlock);
}
