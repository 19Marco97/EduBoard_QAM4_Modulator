#pragma once
#include <stdint.h>

// Testmodus: festes Paket statt Sensorwert senden und jedes Symbol per Log ausgeben
// #define QAM_TEST_FIXED_PACKET

// Tabellen vorberechnen, DAC A/B konfigurieren und Ruhetraeger (Symbol 00) starten.
// Erst nach eduboard2_init() aufrufen.
void qam4_init(void);

// Sendet einen Rahmen: Praeambel (Barker-7) + 18 Datensymbole + 1 Ruhesymbol.
// Blockiert, bis der letzte Puffer in der DAC-Queue liegt (ca. 333 ms).
// Danach laeuft der Ruhetraeger automatisch weiter.
void qam4_send_packet(uint64_t packet);
