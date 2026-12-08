#pragma once
#define EDUBOARD_CPU_BOARD_ESP32_S3
//#define EDUBOARD_CPU_BOARD_ATMEGA328PB

/*LED Config*/
#define CONFIG_ENABLE_LED0
#define CONFIG_ENABLE_LED1
// #define CONFIG_ENABLE_LED2   // conflicts with AN1 (GPIO6)
// #define CONFIG_ENABLE_LED3   // conflicts with PT1000 power on GPIOX1 (GPIO7)
#define CONFIG_ENABLE_LED4
#define CONFIG_ENABLE_LED5
#define CONFIG_ENABLE_LED6
#define CONFIG_ENABLE_LED7

// #define CONFIG_ENABLE_PWMLED

#define CONFIG_ENABLE_WS2812

/*Buzzer Config*/
#define CONFIG_ENABLE_BUZZER

/*Button Config*/
#define CONFIG_ENABLE_SW0
#define CONFIG_ENABLE_SW1
#define CONFIG_ENABLE_SW2
#define CONFIG_ENABLE_SW3

#define CONFIG_ENABLE_ROTARYENCODER

/*Analog Input Config*/
// #define CONFIG_ENABLE_ADC_STREAMING
#define CONFIG_ENABLE_AN0
// #define CONFIG_ENABLE_AN1    // aus: AN1 = GPIOX0 = DAC-Ausgang (JP14)
// #define CONFIG_ENABLE_AN2
// #define CONFIG_ENABLE_AN3
// #define CONFIG_ENABLE_AN4
// #define CONFIG_ADC_DEBUG
#ifdef CONFIG_ENABLE_ADC_STREAMING
    #define CONFIG_ADC_STREAMING_BUFFERSIZE 256
    // #define ADC_STREAM_SAMPLERATE_US    50
    #define ADC_STREAM_SAMPLERATE_US    60
    // #define ADC_STREAM_SAMPLERATE_US    100
    // #define ADC_STREAM_SAMPLERATE_US    120
    // #define ADC_STREAM_SAMPLERATE_US    200
    // #define ADC_STREAM_SAMPLERATE_US    240
    // #define ADC_STREAM_SAMPLERATE_US    300
    // #define ADC_STREAM_SAMPLERATE_US    1000
#endif


/*QAM4-Modulator Config - alle Modulator-Parameter an dieser einen Stelle*/
// #define QAM_PULSE_RECT              // Version 1 zum Vergleich: Rechteckpuls, 156.25 Hz
#ifdef QAM_PULSE_RECT
    #define QAM_SAMPLERATE_US       100     // DAC-Takt 10 kHz
    #define QAM_SAMPLES_PER_PERIOD  64      // -> Traeger 156.25 Hz
    #define QAM_PERIODS_PER_SYMBOL  2       // -> 12.8 ms pro Symbol
    #define QAM_PULSE_SPAN          1       // Rechteck: Puls nur im eigenen Symbol
    #define QAM_DAC_AMP             33      // pro Achse, Spitze 33*sqrt(2) = 46.7 LSB
    #define QAM_SEND_PERIOD_MS      1000
#else
    #define QAM_SAMPLERATE_US       50      // DAC-Takt 20 kHz (Minimum des BSP)
    #define QAM_SAMPLES_PER_PERIOD  20      // -> Traeger 1000 Hz, Viertelperiode = 5 Samples
    #define QAM_PERIODS_PER_SYMBOL  3       // -> 3 ms pro Symbol (333 Bd)
    #define QAM_RC_ROLLOFF          1.0f    // Raised Cosine Roll-off alpha
    #define QAM_PULSE_SPAN          4       // RC-Filterlaenge in Symbolen (+-2), gerade Zahl
    #define QAM_DAC_AMP             31      // pro Achse, Spitze <= 31*1.501 = 46.5 LSB
    #define QAM_SEND_PERIOD_MS      250     // 4 Pakete/s (TMP112 wandelt mit 4 Hz)
#endif
#define QAM_DAC_OFFSET              88      // DC-Mittellage, 88 LSB * 16 mV = 1.41 V
#define QAM_DAC_PEAK_MAX            47      // erlaubte Spitze um die Mittellage (ca. 1.5 Vpp)
#define QAM_SAMPLES_PER_SYMBOL      (QAM_SAMPLES_PER_PERIOD * QAM_PERIODS_PER_SYMBOL)

/*DAC Output Config*/
#define CONFIG_ENABLE_DAC    // conflicts with GPIOX0/GPIOX1 when JP14/JP15 are used
#ifdef CONFIG_ENABLE_DAC
    #define CONFIG_DAC_STREAMING
    #ifdef CONFIG_DAC_STREAMING
        #define CONFIG_DAC_STREAMING_BUFFERSIZE QAM_SAMPLES_PER_SYMBOL  // 1 Puffer = 1 Symbol
        #define DAC_STREAM_SAMPLERATE           QAM_SAMPLERATE_US
    #endif
#endif

/*LCD Config*/
// #define CONFIG_ENABLE_LCD    // aus: DAC-Streaming muss das einzige Geraet am SPI-Bus sein
#ifdef CONFIG_ENABLE_LCD
    // #define CONFIG_LCD_ST7789
    #define CONFIG_LCD_ILI9488
    
    // #define CONFIG_LCD_RESOLUTION_240x240
    // #define CONFIG_LCD_RESOLUTION_240x320
    #define CONFIG_LCD_RESOLUTION_320x480

    // #define CONFIG_USE_VSCREEN
    #define CONFIG_USE_DIFFUPDATE

    #define CONFIG_ENABLE_TOUCH_FT6236
    
    // #define CONFIG_LCD_TEST    
#endif

#define CONFIG_ENABLE_SENSOR_TMP112

#define CONFIG_ENABLE_SENSOR_STK8321

#define CONFIG_ENABLE_SPIFFS

#define CONFIG_ENABLE_RTC
#ifdef CONFIG_ENABLE_RTC
    // #define CONFIG_RTC_RESET_DATA_ON_STARTUP
    // #define CONFIG_RTC_SHOW_TIME
#endif

//#define CONFIG_ENABLE_FLASH //Not yet implemented

//#define CONFIG_ENABLE_SDCARD //Not yet implemented
