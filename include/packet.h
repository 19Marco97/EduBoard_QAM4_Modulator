#pragma once
#include <stdint.h>

// Datenpaket 36 Bit: START | DATA | CHECK, je 12 Bit, alle Felder in Gray Code.
// Belegt die unteren 36 Bit eines uint64_t, hoechstwertiges Bit zuerst.
#define PACKET_BITS     36
#define PACKET_START    0xA5A   // 165.6 C -> kann keine gueltige TMP112-Temperatur sein

uint16_t to_gray(uint16_t value);
uint16_t packet_checksum(uint16_t raw12);
uint64_t packet_build(uint16_t raw12);
