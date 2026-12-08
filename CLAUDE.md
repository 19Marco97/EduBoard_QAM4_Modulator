# CLAUDE.md – EduBoard QAM4-Modulator (Sender)

Schulprojekt (Juventus Technikerschule): Das Eduboard2 (ESP32-S3) liest die Temperatur
des TMP112, packt sie in unser 36-Bit-Datenpaket, moduliert es mit QAM4 und gibt das
Signal über den DAC (MCP4802) an die Pins aus. Dort wird die **Hardware der
Vorgängergruppe** (2.4-GHz-Audio-Transceiver-Stufe) eingesteckt.

Leitsatz: **schlicht und funktional.** Kleines Schulprojekt, keine Features auf Vorrat.

## Signalkette

```
TMP112 (I2C) ──► 12-Bit-Rohwert ──► Datenpaket 36 Bit (Gray) ──► QAM4: 18 Symbole
      ──► Rahmen-Wellenform (Raised Cosine, 1 kHz) ──► MCP4802 (SPI, 20 kHz) ──► DAC-Pins ──► Vorgänger-HW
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
- Messrate: 1 Wert pro Paket, alle 250 ms (`QAM_SEND_PERIOD_MS`). Der TMP112 wandelt mit 4 Hz.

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

**Entscheide (fix, nicht neu diskutieren):** QAM4 (kein QAM16), Präambel für
Kreuzkorrelation im Empfänger, Viertelperioden-Abtastung im Empfänger.
**Version 2:** Raised Cosine (nicht Root-RC: der Empfänger hat kein Matched Filter und
entscheidet in der Symbolmitte), Träger 1 kHz. Version 1 (Rechteck, 156.25 Hz) bleibt per
`#define QAM_PULSE_RECT` baubar.

- 36 Bit → **18 Symbole** à 2 Bit, MSB-Paar zuerst.
- Mapping (Gray-codiert, wie in unserer Dokumentation):

| Bits | I  | Q  |
|------|----|----|
| 00   | +1 | +1 |
| 01   | −1 | +1 |
| 11   | −1 | −1 |
| 10   | +1 | −1 |

- Pulsformung auf I und Q (Basisband): `I(n) = Σk I_k · p(n − k·SPS − SPS/2)`, gleich für Q.
  Symbolmitte = Sample `k·SPS + SPS/2`, dort ist das RC-Signal ISI-frei.
- Sample: `dac[n] = OFFSET + round(AMP * (I(n)*cos(2πn/SPP) + Q(n)*sin(2πn/SPP)))`
- Beim Init: Pulstabelle und cos/sin-Tabellen (int16, Q14) mit `float` vorberechnen,
  Pegel-Worst-Case prüfen (Fehler-Log, falls über ±47 LSB).
- Pro Paket: ganze Rahmen-Wellenform mit Ganzzahl-Arithmetik in ein statisches Array
  rechnen (RC: 31 × 60 = 1860 Byte, Rect: 27 × 128 = 3456 Byte), dann blockweise
  (1 Block = 1 Symbol) an `dac_load_stream_data()`. Kein `float` im Sendepfad.

### Rahmen

```
[Ruhe: 3 Symbole] [Präambel: Barker-7, 7 Symbole] [18 Datensymbole] [Ruhe: 3 Symbole] (+1 Ruheblock) → Ruheträger
```

- Barker-7: `{-1,-1,-1,+1,+1,-1,+1}`, dabei **+1 → Symbol 00**, **−1 → Symbol 11**.
- Ruhe-Ein-/Ausschwingen: `SPAN/2 + 1` Ruhesymbole (RC: 3, Rect: 1). Sie gehen durch
  denselben RC-Filter, deshalb sind der erste und der letzte Block genau gleich wie der
  Ruheträger, und es gibt keinen Sprung. Jeder Puffer ist eine ganze Zahl von
  Trägerperioden lang und beginnt bei Phase 0.
- Zwischen den Paketen läuft der **Ruheträger** = Symbol 00 weiter. Er hält die AGC/den
  Kompander des Funkmoduls stabil, so macht es auch der Vorgänger.
- **Treiber-Eigenheit:** Bei leerer Queue wechselt der Treiber weiter zwischen seinen
  zwei Puffern A/B. Nach einer Pause schreibt er den ersten neuen Block in **beide**
  Puffer, auch in den, der gerade läuft. Deshalb: erster Block reiner Ruheträger, am
  Ende ein zusätzlicher Ruheblock, damit beide Puffer Ruheträger enthalten.
- Paketdauer RC: 31 Symbole × 3 ms = 93 ms (Präambel + Daten 75 ms), 1 Paket alle 250 ms.

### Parameter Version 2 (alle in `eduboard2_config.h`, QAM-Block)

| Parameter | V1 `QAM_PULSE_RECT` | V2 Raised Cosine |
|---|---|---|
| DAC-Takt `QAM_SAMPLERATE_US` | 100 µs (10 kHz) | 50 µs (20 kHz) |
| `QAM_SAMPLES_PER_PERIOD` | 64 → 156.25 Hz | 20 → 1000 Hz |
| `QAM_PERIODS_PER_SYMBOL` | 2 → 12.8 ms | 3 → 3 ms (333 Bd) |
| `QAM_RC_ROLLOFF` | – | 1.0 (Überschwingen nur 6 %) |
| `QAM_PULSE_SPAN` | 1 | 4 Symbole (±2) |
| `QAM_DAC_AMP` | 33 | 31 (Worst-Case-Spitze 46.5 LSB) |
| `QAM_SEND_PERIOD_MS` | 1000 | 250 |
| Bitrate Burst / effektiv | 156 / 36 bit/s | 667 / 144 bit/s |

Ausweichlösung, falls 50 µs den Timer überlastet: `QAM_SAMPLERATE_US 60` → 833 Hz.

## 4. DAC-Ausgabe (kompatibel zur Vorgänger-Hardware)

Die Pegel bleiben wie beim Vorgänger, Timing siehe Tabelle oben:

| Parameter | Wert |
|---|---|
| DAC | MCP4802, 8 Bit, Gain 2× → 16 mV/LSB |
| Samplerate | `DAC_STREAM_SAMPLERATE = QAM_SAMPLERATE_US` (Minimum BSP: 50 µs) |
| Puffer | `CONFIG_DAC_STREAMING_BUFFERSIZE = QAM_SAMPLES_PER_SYMBOL` = 1 Symbol |
| `QAM_DAC_OFFSET` | 88 LSB ≈ 1.41 V (DC-Mittellage) |
| Spitze | max. ±47 LSB (`QAM_DAC_PEAK_MAX`) ≈ 1.5 Vpp |

- API: `dac_set_config(DAC_A/B, DAC_GAIN_2, true); dac_update();` beim Init,
  danach `dac_load_stream_data(dataA, dataB)` – blockiert, wenn die Queue (2 Puffer) voll ist.
  Diese Blockade gibt den Sendetakt vor; **kein zusätzliches `vTaskDelay` im Sendepfad.**
- **DAC A und DAC B geben dasselbe Signal aus** (wie beim Vorgänger), damit die
  Vorgänger-Hardware egal an welchem Kanal funktioniert.
  Optional per `#define QAM_DACB_TRIGGER`: DAC B als Oszi-Trigger (hoch während Präambel).
- Bekannter harmloser Treiberfehler: `dataB` nutzt die Config von DAC_A. Nicht anfassen.

### Konfiguration `components/eduboard2/eduboard2_config.h`

Das ist die **einzige** Datei in `components/`, die geändert werden darf.

- Oben steht der QAM-Block mit allen Modulator-Parametern. `CONFIG_ENABLE_DAC` und
  `CONFIG_DAC_STREAMING` sind aktiv, Puffergrösse und Takt werden aus dem QAM-Block übernommen.
- `CONFIG_ENABLE_AN1` ist aus: AN1 = GPIOX0 = DAC-Ausgang. DAC-Pins nie als GPIO/ADC nutzen.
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

### Was sich für den Empfänger ändert (V1 → V2)

| | V1 | V2 |
|---|---|---|
| Träger | 156.25 Hz | **1000 Hz**, bei 20 kHz ADC = 20 Samples/Periode, Viertel = 5 |
| Symboldauer | 12.8 ms (2 Perioden) | **3 ms = 60 Samples (3 Perioden)** |
| Abtastzeitpunkt | beliebig im Symbol (Rechteck) | **nur die mittlere Periode**: Samples 20/25/30/35 nach Symbolbeginn (1.0/1.25/1.5/1.75 ms). Symbolmitte = Sample 30 (ISI-frei) |
| Demodulation | – | `I ∝ s[20] − s[30]`, `Q ∝ s[25] − s[35]` (cos ab Phase 0 bei Sample 20) |
| Präambel | 7 Blöcke mit harten 180°-Sprüngen | weiche RC-Übergänge, Barker-7 auf der Diagonalen 00 (+1,+1) ↔ 11 (−1,−1). Korrelationsvorlage = echte TX-Wellenform (CSV aus Testmodus) oder Korrelation auf den demodulierten Symbolwerten |
| Rahmen | 7 + 18 + 1 | 3 Ruhe + 7 Präambel + 18 Daten + 3 Ruhe; Daten beginnen 7 × 3 ms = 21 ms nach Präambelbeginn |
| Paketabstand | 1 s | 250 ms (Paket 93 ms, Rest Ruheträger) |
| Amplitude | Ruheträger 46.7 LSB Spitze | Ruheträger 43 LSB Spitze (AMP 31), Datenspitzen bis 46.5 LSB |
| Taktabweichung | unkritisch | Quarz ±40 ppm → < 4 µs über ein Paket, vernachlässigbar |

## Code-Struktur (Vorschlag, schlank halten)

```
src/main.c          eduboard2_init(), Modulator-Init, 1 Task: lesen → Paket → senden, QAM_SEND_PERIOD_MS
src/packet.c/.h     to_gray(), packet_build(uint16_t raw12) → uint64_t (36 Bit)
src/qam4.c/.h       qam4_init() (Puls-/Trägertabellen, Pegelprüfung, DAC-Config, Ruheträger),
                    qam4_send_packet(uint64_t) (Rahmen-Wellenform berechnen, blockweise senden)
```

Keine Queue-Kette wie beim Vorgänger nötig – ein einzelner Task reicht.
Bekannte Fehler des Vorgängers nicht übernehmen (`vTaskDelay` ausserhalb der Schleife,
`vTaskDelay(500)` vor jedem Paket, vertauschte I/Q-Parameternamen).

## Testen

1. `pio run` muss ohne Fehler bauen.
2. Testmodus (`#define QAM_TEST_FIXED_PACKET`): festes Paket statt Sensorwert senden,
   jedes Symbol (Bitpaar, I, Q) per `ESP_LOGI` ausgeben, die Wellenform des ersten
   Pakets einmal als CSV (`CSV_START` … `CSV_END`, Spalten `n,t_ms,I,Q,dac`).
3. Am Oszi an GPIOX0 (RC): 1-kHz-Träger, Mittelwert ≈ 1.41 V, max. ≈ 1.5 Vpp,
   weiche Übergänge (keine Phasensprünge) im 3-ms-Raster, Paket ca. 93 ms alle 250 ms,
   dazwischen Ruheträger. Mit `QAM_PULSE_RECT`: wie V1 (156 Hz, 12.8 ms, harte Sprünge).
4. Erst danach Vorgänger-Hardware einstecken.

Keine Aussage «funktioniert» ohne Build-Erfolg; Hardware-Tests macht der User selbst.

## Arbeitsweise für Claude

- Kleine Schritte, nach jedem Schritt bauen.
- Vor grösseren Änderungen kurz Plan nennen. Keine neuen Bibliotheken ohne Rückfrage.
- Entscheide oben (QAM4, Pegel, Timing, Paketformat) nicht eigenmächtig ändern.
- Commits nur auf Wunsch des Users.
