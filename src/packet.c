#include "packet.h"

// Binaerwert -> Gray Code (benachbarte Werte unterscheiden sich in nur 1 Bit)
uint16_t to_gray(uint16_t value)
{
    return value ^ (value >> 1);
}

// Pruefsumme: Summe der drei 4-Bit-Nibbles des Temperaturwerts, nur die untersten 4 Bit.
// Berechnet ueber den Binaerwert (vor dem Gray Code), Ergebnis 0x000..0x00F.
uint16_t packet_checksum(uint16_t raw12)
{
    return (((raw12 >> 8) & 0xF) + ((raw12 >> 4) & 0xF) + (raw12 & 0xF)) & 0xF;
}

// Baut das 36-Bit-Paket START | DATA | CHECK, jedes Feld einzeln in Gray Code
uint64_t packet_build(uint16_t raw12)
{
    raw12 &= 0x0FFF;
    uint64_t start = to_gray(PACKET_START) & 0x0FFF;
    uint64_t data  = to_gray(raw12) & 0x0FFF;
    uint64_t check = to_gray(packet_checksum(raw12)) & 0x0FFF;
    return (start << 24) | (data << 12) | check;
}
