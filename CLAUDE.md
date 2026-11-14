# CLAUDE.md – EduBoard QAM4-Modulator (Sender)

Schulprojekt (Juventus Technikerschule): Das Eduboard2 (ESP32-S3) liest die Temperatur
des TMP112, packt sie in unser 36-Bit-Datenpaket, moduliert es mit QAM4 und gibt das
Signal über den DAC (MCP4802) an die Pins aus. Dort wird die **Hardware der
Vorgängergruppe** (2.4-GHz-Audio-Transceiver-Stufe) eingesteckt.

Leitsatz: **schlicht und funktional.** Kleines Schulprojekt, keine Features auf Vorrat.

## Signalkette

```
TMP112 (I2C) ──► 12-Bit-Rohwert ──► Datenpaket 36 Bit (Gray) ──► QAM4: 18 Symbole
      ──► Präambel + Symbole als DAC-Puffer ──► MCP4802 (SPI, 10 kHz) ──► DAC-Pins ──► Vorgänger-HW
```

## Repo & Umgebung

- Unser Repo: `C:\Projects\QAM_Projekt` → github.com/19Marco97/EduBoard_QAM4_Modulator
- Ausgangslage: leeres Eduboard2-Template (`src/main.c` ist leer), BSP liegt in `components/eduboard2`.
- PlatformIO + ESP-IDF, Board `esp32-s3-devkitc-1`, Upload per `esptool` über **COM4**
  (siehe `platformio.ini`). Bauen: `pio run`, Flashen: `pio run -t upload`,
  Monitor: `pio device monitor` (115200). Alternativ `build.cmd` / `upload.cmd`.
  Bei «Zugriff verweigert» auf COM4: Serial Monitor schliessen, er hält den Port offen.
- Alle Quellen in `src/` werden per `GLOB_RECURSE` automatisch gebaut, Header in `include/`.
- Kommentare und Log-Texte auf Deutsch.

## Referenzen (nur lesen!)

1. **Vorgänger-Software:** https://github.com/nic8854/QAM_Projekt
   Gehört nicht uns: **nichts daran ändern, nicht pushen, keine Issues/PRs.**
   Nur als Vorlage lesen. Relevant: `src/QamModulator.c` (DAC-Streaming, Offset/Amplitude),
   `components/eduboard2/eduboard2_config.h` (TX-Konfiguration).
   Der Vorgänger nutzt **16-QAM** und ein 64-Bit-Paket. Wir übernehmen davon nur das
   Analog-Timing und die Pegel, damit ihre Hardware unverändert passt.
2. **Unser früherer Code:** `C:\Projects\QAM_Modulator\src\main.c` enthält bereits
   `to_gray()` und den Paketaufbau (START/DATA/CHECK). Exakte Prüfsummen-Berechnung und
   Reihenfolge (Gray vor/nach Prüfsumme) **von dort übernehmen**, nicht neu erfinden.
   Falls der Ordner nicht erreichbar ist: den User fragen.

Der DAC-Treiber und `eduboard2_defines.h` sind in unserem Repo identisch mit dem des Vorgängers.

## 1. Temperatur lesen

- BSP-Funktion `tmp112_get_value()` (gibt `float` °C, Auflösung 0.0625 °C) nach `eduboard2_init()`.
  TMP112 hängt an I2C SDA = IO2, SCL = IO1, Adresse 0x48.
- Für das Paket zurück in den 12-Bit-Zweierkomplement-Rohwert:
  `uint16_t raw12 = (uint16_t)((int16_t)lroundf(t / 0.0625f)) & 0x0FFF;`
- Messrate: 1 Wert pro Sekunde.

## 2. Unser Datenpaket (36 Bit)

| Feld  | Bits | Inhalt |
|-------|------|--------|
| START | 12   | `0xA5A` – kann keine gültige Temperatur sein (TMP112: −55…+150 °C) |
| DATA  | 12   | Temperatur-Rohwert (12 Bit) |
| CHECK | 12   | einfache Prüfsumme über die Nibbles des Temperaturwerts |

- Alle Felder im **Gray Code**: `gray = wert ^ (wert >> 1)`.
- Paket als `uint64_t` (untere 36 Bit belegt), Reihenfolge **MSB zuerst**: START, DATA, CHECK.
- Prüfsumme bleibt. Hamming (7,4) nur, falls am Schluss Zeit übrig ist – nicht jetzt.

## 3. QAM4-Modulation

**Entscheide (fix, nicht neu diskutieren):** QAM4 (kein QAM16), kein Raised Cosine,
Präambel für Kreuzkorrelation im Empfänger, Viertelperioden-Abtastung im Empfänger.

- 36 Bit → **18 Symbole** à 2 Bit, MSB-Paar zuerst.
- Mapping (Gray-codiert, wie in unserer Dokumentation):

| Bits | I  | Q  |
|------|----|----|
| 00   | +1 | +1 |
| 01   | −1 | +1 |
| 11   | −1 | −1 |
| 10   | +1 | −1 |

- Sample: `dac[n] = OFFSET + round(AMP * (I*cos(2πn/64) + Q*sin(2πn/64)))`
- Die 4 Symbol-Wellenformen **einmalig beim Init vorberechnen** (`symTab[4][64]`).
  Senden = nur noch Tabellen an den DAC-Treiber geben. Kein `float` im Sendepfad.

### Rahmen

```
[Präambel: Barker-7, 7 Symbole] [18 Datensymbole] [1 Ruhesymbol] → danach Ruheträger
```

- Barker-7: `{-1,-1,-1,+1,+1,-1,+1}`, dabei **+1 → Symbol 00**, **−1 → Symbol 11**.
- Zwischen den Paketen läuft der **Ruheträger** = Symbol 00 weiter (der DAC-Treiber
  spielt den letzten Puffer ohnehin endlos). Er hält die AGC/den Kompander des
  Funkmoduls stabil – so macht es auch der Vorgänger.
- Paketdauer: 26 Symbole × 12.8 ms ≈ 333 ms → bei 1 Paket/s problemlos.

## 4. DAC-Ausgabe (kompatibel zur Vorgänger-Hardware)

Diese Werte **so übernehmen**, sie entsprechen dem, was die Hardware der Vorgänger erwartet:

| Parameter | Wert |
|---|---|
| DAC | MCP4802, 8 Bit, Gain 2× → 16 mV/LSB |
| Samplerate | `DAC_STREAM_SAMPLERATE 100` (µs) → 10 kHz |
| Puffer | `CONFIG_DAC_STREAMING_BUFFERSIZE 64` = 1 Trägerperiode |
| Träger | 64 Samples/Periode → **156.25 Hz** |
| Symboldauer | 2 Perioden → Puffer 2× `dac_load_stream_data()` → 12.8 ms |
| `OFFSET` | 88 LSB ≈ 1.41 V (DC-Mittellage) |
| `AMP` | 33 LSB pro Achse → ≈ 1.5 Vpp Gesamtsignal |

- API: `dac_set_config(DAC_A/B, DAC_GAIN_2, true); dac_update();` beim Init,
  danach `dac_load_stream_data(dataA, dataB)` – blockiert, wenn die Queue (2 Puffer) voll ist.
  Diese Blockade gibt den Sendetakt vor; **kein zusätzliches `vTaskDelay` im Sendepfad.**
- **DAC A und DAC B geben dasselbe Signal aus** (wie beim Vorgänger), damit die
  Vorgänger-Hardware egal an welchem Kanal funktioniert.
  Optional per `#define QAM_DACB_TRIGGER`: DAC B als Oszi-Trigger (hoch während Präambel).
- Bekannter harmloser Treiberfehler: `dataB` nutzt die Config von DAC_A. Nicht anfassen.

### Konfiguration `components/eduboard2/eduboard2_config.h`

Das ist die **einzige** Datei in `components/`, die geändert werden darf.

- `#define CONFIG_ENABLE_DAC` und `#define CONFIG_DAC_STREAMING` aktivieren,
  `BUFFERSIZE 64`, `SAMPLERATE 100` (aktuell steht 256 / 60 – ändern).
- **LCD deaktivieren** (`CONFIG_ENABLE_LCD` und damit Touch auskommentieren):
  DAC-Streaming muss das einzige Gerät am SPI-Bus sein, sonst `#error` in
  `eduboard2_defines.h`. Anzeige daher über `ESP_LOGI` (Serial) und LEDs.
- `CONFIG_ENABLE_FLASH` und `CONFIG_ENABLE_SDCARD` bleiben aus (teilen CS/LDAC mit dem DAC).
- LED2/LED3 bleiben aus (GPIO6/GPIO7 = GPIOX0/GPIOX1).

### Pins

- SPI zum DAC: MOSI = IO13, SCK = IO14, CS = IO3, LDAC = IO10 (vom BSP gesetzt).
- Laut Kommentar in der Config liegen die DAC-Ausgänge mit den **Jumpern JP14/JP15** auf
  **GPIOX0 / GPIOX1** (IO6 / IO7). Dort wird die Vorgänger-Hardware eingesteckt.
  ⚠️ Am Board/Schema bestätigen, bevor das als Fakt in Doku oder Code steht.
- Zur Info Empfänger (später): Vorgänger liest auf `AN1` (= IO6) mit 50 µs.

## Code-Struktur (Vorschlag, schlank halten)

```
src/main.c          eduboard2_init(), Modulator-Init, 1 Task: lesen → Paket → senden, 1 s Takt
src/packet.c/.h     to_gray(), packet_build(uint16_t raw12) → uint64_t (36 Bit)
src/qam4.c/.h       qam4_init() (Tabellen + DAC-Config + Ruheträger), qam4_send_packet(uint64_t)
```

Keine Queue-Kette wie beim Vorgänger nötig – ein einzelner Task reicht.
Bekannte Fehler des Vorgängers nicht übernehmen (`vTaskDelay` ausserhalb der Schleife,
`vTaskDelay(500)` vor jedem Paket, vertauschte I/Q-Parameternamen).

## Testen

1. `pio run` muss ohne Fehler bauen.
2. Testmodus (`#define QAM_TEST_FIXED_PACKET`): festes Paket statt Sensorwert senden,
   jedes Symbol (Bitpaar, I, Q) einmal per `ESP_LOGI` ausgeben.
3. Am Oszi an GPIOX0: 156-Hz-Träger, Mittelwert ≈ 1.41 V, ≈ 1.5 Vpp,
   Phasensprünge an Symbolgrenzen (alle 12.8 ms), Paket ca. 333 ms, dann Ruheträger.
4. Erst danach Vorgänger-Hardware einstecken.

Keine Aussage «funktioniert» ohne Build-Erfolg; Hardware-Tests macht der User selbst.

## Arbeitsweise für Claude

- Kleine Schritte, nach jedem Schritt bauen.
- Vor grösseren Änderungen kurz Plan nennen. Keine neuen Bibliotheken ohne Rückfrage.
- Entscheide oben (QAM4, Pegel, Timing, Paketformat) nicht eigenmächtig ändern.
- Commits nur auf Wunsch des Users.
