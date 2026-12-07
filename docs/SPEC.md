# TORQUISE – Produktspezifikation (Kurzfassung)

Die vollständige, laufend gepflegte Spezifikation liegt als Dokument in Claude:
„cyan/n Neubau – Analyse des Originals & Produktspezifikation“.

## Module

| Modul | Aufgabe |
| --- | --- |
| RCY | Slice-Sequencer: 16 Slices, 32 Steps, Spuren Step/Slice/Pitch/Filter/Roll/Reverse, 11 Speicher |
| LOP1–4 | Loop-Spuren mit Engines Normal, Grain, Drill, Ext In (nur LOP1) |
| ETR | Drum-Machine: BD, SD, LT/HT, CH/OH, PC, Accent; 16 Steps, 11 Pattern |
| EFX1/EFX2 | Send-Effekte: Echo, Echo-LoFi, Echo-LR, Echo-Grain, Chorus, Flange, Cycring, Overtone, Reverb, Reflector, Gravitor, Limiter |
| XFD | Crossfader LOP3 ↔ LOP4 |
| Master | BPF → RTG → WID → EQS → LMT → Warm; Ausgänge MIX und BUS2 |
| SEQ | Bpm, Steps, Shuffle, Run; Ableton Link und MIDI-Clock (M5) |

## Meilensteine

1. **Fundament und Oberfläche** – Parameter, Takt, komplettes Layout *(fertig)*
2. **Loop-Spuren LOP1–4** – Engines inkl. Ext In auf allen Spuren, Live-Aufnahme mit Overdub, Follow Actions, Freeze, Time-Stretch *(fertig)*
3. **Slicer RCY und Drums ETR** *(fertig)* – Auto-Slicing, eigene Samples/Kits, P-Locks, Wahrscheinlichkeit, Ratchets, Euklid, MIDI-Out
4. **Effekte und Master** – plus Beat-Repeat, Tape-Stop, DJ-Filter, Modulatoren
5. **Steuerung und Sync** – MIDI-Learn, UC-33-Profil, OSC, Ableton Link, MIDI-Clock, Macros, Szenen-Morph, REC, Mehrspur-LiveREC
6. **Bühnenreif** – Presets inkl. .pgm-Import, Undo, Szenen, Installer

## Farb-CI

| Rolle | Hex |
| --- | --- |
| Akzent | `#6FF6F3` |
| Highlight | `#C8FFFF` |
| Mittel (Wertefelder) | `#4A9FA2` |
| Inaktiv | `#2A5458` |
| Panel | `#0C2224` |
| Grund | `#030A0B` |
| Aufnahme | `#FF3B30` |
