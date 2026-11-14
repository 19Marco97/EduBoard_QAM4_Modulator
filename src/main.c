
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "eduboard2.h"

#define TAG "PT1000"

// PT1000 Parameter gemäss DIN EN IEC 60751 
#define PT1000_R0_OHM                   1000.0f
#define PT1000_A                        3.9083e-3f
#define PT1000_B                       -5.775e-7f
#define PT1000_C                       -4.183e-12f
#define PT1000_MIN_TEMP_C              -200.0f
#define PT1000_MAX_TEMP_C               850.0f

// Spannungsteiler Setup
#define PT1000_REF_RESISTOR_OHM         994.0f
#define PT1000_ADC_REF_MV               3240.0f
#define PT1000_IS_LOW_SIDE_SENSOR       1

#define PT1000_POWER_GPIO               GPIO_GPIOX1
#define PT1000_POWER_SETTLE_TIME_MS     25
#define UPDATE_TIME_MS                  500

// Berechnet die Breite eines Textes in Pixeln anhand der geladenen Schriftart.
static int text_width_px(FontxFile *fx, const char *text)
{
    int width = 0;
    unsigned char glyph[128];
    unsigned char pw = 0;
    unsigned char ph = 0;

    for (size_t i = 0; i < strlen(text); ++i) {
        if (GetFontx(fx, (uint8_t)text[i], glyph, &pw, &ph)) {
            width += (int)pw;
        }
    }
    return width;
}

// Berechnet die X-Position, damit ein Text horizontal zentriert angezeigt wird.
static int center_x_for_text(FontxFile *fx, const char *text)
{
    const int text_px = text_width_px(fx, text);
    int x = (lcdGetWidth() - text_px) / 2;
    if (x < 0) {
        x = 0;
    }
    return x;
}

// Wandelt die gemessene ADC-Spannung in den Widerstand des PT1000 um.
static float pt1000_resistance_from_mv(float sensor_mv)
{
    if (sensor_mv < 1.0f) {
        sensor_mv = 1.0f;
    }
    if (sensor_mv > (PT1000_ADC_REF_MV - 1.0f)) {
        sensor_mv = PT1000_ADC_REF_MV - 1.0f;
    }

#if PT1000_IS_LOW_SIDE_SENSOR
    // 3V3 -> Rref -> AN0 -> Rpt1000 -> GND
    return PT1000_REF_RESISTOR_OHM * sensor_mv / (PT1000_ADC_REF_MV - sensor_mv);
#else
    // 3V3 -> Rpt1000 -> AN0 -> Rref -> GND
    return PT1000_REF_RESISTOR_OHM * (PT1000_ADC_REF_MV - sensor_mv) / sensor_mv;
#endif
}

// Berechnet den erwarteten PT1000-Widerstand bei einer bestimmten Temperatur.
static float pt1000_resistance_at_temp(float temperature_c)
{
    const float t = temperature_c;
    float ratio = 1.0f + (PT1000_A * t) + (PT1000_B * t * t);

    if (t < 0.0f) {
        ratio += PT1000_C * (t - 100.0f) * t * t * t;
    }

    return PT1000_R0_OHM * ratio;
}

// Berechnet aus dem PT1000-Widerstand die Temperatur nach IEC-60751.
static float pt1000_temperature_from_ohm(float resistance_ohm)
{
    const float min_resistance = pt1000_resistance_at_temp(PT1000_MIN_TEMP_C);
    const float max_resistance = pt1000_resistance_at_temp(PT1000_MAX_TEMP_C);
    if ((resistance_ohm < min_resistance) || (resistance_ohm > max_resistance)) {
        return NAN;
    }

    // For T >= 0 C the IEC 60751 model is purely quadratic.
    if (resistance_ohm >= PT1000_R0_OHM) {
        // Invert IEC60751 with the quadratic part: R = R0 * (1 + A*T + B*T^2)
        const float ratio = resistance_ohm / PT1000_R0_OHM;
        const float discriminant = (PT1000_A * PT1000_A) - (4.0f * PT1000_B * (1.0f - ratio));
        if (discriminant < 0.0f) {
            return NAN;
        }
        return (-PT1000_A + sqrtf(discriminant)) / (2.0f * PT1000_B);
    }

    // For T < 0 C include the additional C term and solve numerically.
    float low_c = PT1000_MIN_TEMP_C;
    float high_c = 0.0f;
    for (int i = 0; i < 24; ++i) {
        const float mid_c = (low_c + high_c) * 0.5f;
        const float mid_resistance = pt1000_resistance_at_temp(mid_c);

        if (mid_resistance > resistance_ohm) {
            high_c = mid_c;
        } else {
            low_c = mid_c;
        }
    }

    return (low_c + high_c) * 0.5f;
}

// Initialisiert den GPIO, der den PT1000-Spannungsteiler versorgt.
static void pt1000_power_init(void)
{
    gpio_reset_pin(PT1000_POWER_GPIO);
    gpio_set_direction(PT1000_POWER_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(PT1000_POWER_GPIO, 0);
}

// Schaltet die Versorgung des PT1000-Spannungsteilers ein oder aus.
static void pt1000_power_set(bool enabled)
{
    gpio_set_level(PT1000_POWER_GPIO, enabled ? 1 : 0);
}

// Liest ADC-Rohwert und Spannung und berechnet daraus Widerstand sowie Temperatur.
static void pt1000_read_measurement(uint32_t *raw, uint32_t *mv, float *resistance, float *temperature)
{
    pt1000_power_set(true);
    vTaskDelay(pdMS_TO_TICKS(PT1000_POWER_SETTLE_TIME_MS));

    // Discard the first conversion after power-up so the divider can settle.
    (void)adc_get_raw(AN0);
    (void)adc_get_voltage_mv(AN0);
    vTaskDelay(pdMS_TO_TICKS(5));

    *raw = adc_get_raw(AN0);
    *mv = adc_get_voltage_mv(AN0);
    pt1000_power_set(false);

    *resistance = pt1000_resistance_from_mv((float)(*mv));
    *temperature = pt1000_temperature_from_ohm(*resistance);
}

// FreeRTOS-Task fuer die periodische PT1000-Messung und Anzeige auf dem LCD.
static void pt1000_task(void *param)
{
    (void)param;
    char line0[64];
    char line1[64];
    char line2[64];

    lcdFillScreen(BLACK);
    pt1000_power_init();

    for (;;) {
        uint32_t raw = 0;
        uint32_t mv = 0;
        float resistance = 0.0f;
        float temperature = NAN;

        pt1000_read_measurement(&raw, &mv, &resistance, &temperature);

        snprintf(line0, sizeof(line0), "PT1000 Temperatur");
        snprintf(line1, sizeof(line1), "T = %6.2f C", temperature);
        snprintf(line2, sizeof(line2), "U=%4lumV R=%7.1fOhm", (unsigned long)mv, resistance);

        const int x0 = center_x_for_text(fx32G, line0);
        const int x1 = center_x_for_text(fx32G, line1);
        const int x2 = center_x_for_text(fx32G, line2);

        // Clear the full text area before redrawing changing values.
        lcdDrawFillRect(0, 80, SCREEN_MAX_X - 1, 225, BLACK);
        lcdDrawString(fx32G, x0, 108, line0, WHITE);
        lcdDrawString(fx32G, x1, 148, line1, WHITE);
        lcdDrawString(fx32G, x2, 188, line2, WHITE);
        lcdUpdateVScreen();

        ESP_LOGI(TAG, "raw=%lu mv=%lu R=%.2f ohm T=%.2f C",
                 (unsigned long)raw,
                 (unsigned long)mv,
                 resistance,
                 temperature);

        vTaskDelay(pdMS_TO_TICKS(UPDATE_TIME_MS));
    }
}

// Startpunkt der Firmware: initialisiert das Board und startet die PT1000-Task.
void app_main(void)
{
    eduboard2_init();

    xTaskCreate(
        pt1000_task,
        "pt1000_task",
        4096,
        NULL,
        10,
        NULL
    );
}
