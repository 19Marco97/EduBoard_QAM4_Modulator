#pragma once
#include <stdint.h>

// Parameter (Takt, Traeger, Pulsform, Amplitude, Sendeperiode) stehen gesammelt in
// components/eduboard2/eduboard2_config.h. Dort schaltet QAM_PULSE_RECT auf Version 1 zurueck.

// Testmodus: festes Paket statt Sensorwert senden, jedes Symbol per Log ausgeben
// und die Wellenform des ersten Pakets einmal als CSV ausgeben
// #define QAM_TEST_FIXED_PACKET

// Pulstabelle und Traegertabellen vorberechnen, Pegel pruefen, DAC A/B konfigurieren
// und Ruhetraeger (Symbol 00) starten. Erst nach eduboard2_init() aufrufen.
void qam4_init(void);

// Sendet einen Rahmen: Ruhe-Einschwingen + Praeambel (Barker-7) + 18 Datensymbole
// + Ruhe-Ausschwingen. Die Wellenform wird vorab komplett berechnet und dann
// blockweise (1 Block = 1 Symbol) an den DAC-Treiber gegeben.
// Blockiert, bis der letzte Block in der DAC-Queue liegt. Danach laeuft der Ruhetraeger weiter.
void qam4_send_packet(uint64_t packet);
