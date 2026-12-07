# TORQUISE

**Improvisational sample looper for macOS** – ein moderner Neubau des legendären Max/MSP-Loopers *cyan/n* (Katsuhiro Chiba, audiooo, 2003–2008) als native App in C++/JUCE.

Slice-Sequencer (RCY), vier Loop-/Granular-Spuren (LOP1–4), Drum-Machine (ETR), zwei Send-Effekte mit 13 Algorithmen, Master-Kette und Recorder – alles live veränderbar, ohne die Wiedergabe zu stoppen.

## Stand: Meilenstein 3 – Slicer RCY und Drum-Machine ETR

**RCY (Slice-Sequencer)**
- 16 Slices über die gewählte Region (All … 1/16, Random), **Grid 16** oder **Auto**: Transienten-Erkennung (spektraler Flux, adaptive Schwelle, Empfindlichkeit „Sens“) mit zeitgenauer Nachkorrektur, Schnitte auf Nulldurchgängen
- 32 Steps mit Spuren Step, Slice, Pitch (Halbtonraster, Shift = frei), Filter, Roll, Reverse; Random/Reset pro Spur inkl. „Half range“ und „Only octaves“
- Zwei Stimmen mit 3-ms-Übergabe, Glide, Attack/Decay, Tiefpass pro Trigger (f, q, Filter-Spur)

**ETR (Drum-Machine)**
- 7 Stimmen PC, OH, CH, HT, LT, SD, BD + Accent-Reihe; Synthese: BD (Sinus + Pitch-Hüllkurve + Click), SD (2 Töne + Bandpass-Rauschen), Toms, Hats (6 Rechteck-Oszillatoren im 808-Verhältnis, CH würgt OH ab), PC (2-Operator-FM)
- **Eigene Samples** pro Reihe (Drag & Drop oder Klick), Tune/Decay/Color wirken auch auf Samples; **Kits** speichern/laden (`~/Music/TORQUISE/Kits/*.torqkit`, mit allen Stimmen-Parametern)
- Global: S Rate (Sample-Reduktion), Tone, Soft Attack; **MIDI-Out** mit Note pro Reihe und Kanal
- Voice-Editor über „Edit“ (das frühere ETR-Fenster)

**Für beide Sequencer**
- **Parameter-Locks**: Alt-Klick auf einen Step, Regler drehen – der Wert gilt nur für diesen Step (Esc beendet)
- Rechtsklick auf einen Step: **Wahrscheinlichkeit**, **Bedingung** (1:2 … 4:4, Fill, !Fill, Pre, !Pre), **Ratchet** 2–8, **Velocity**
- **Euklidische Rhythmen** pro ETR-Reihe (Pulse, Rotation)
- **11 Speicherplätze** pro Sequencer: Klick = abrufen, Shift-Klick = speichern; Function-Menü: Store, Undo, Copy, Paste
- Fill-Taste in ETR

## Meilenstein 2 – Loop-Spuren LOP1–4

**Engine (geprüft mit Offline-Tests, siehe unten)**
- Vier Loop-Spuren, sample-genau am Master-Takt verriegelt (driftfrei)
- Engines: **Normal** (Sync per *Pitch* wie im Original oder per *Stretch*: WSOLA-Time-Stretch, Tonhöhe bleibt), **Grain** (4 Grains, Tune/Size/Random), **Drill** (tempo-gerasterte Stotter-Slices mit Pitch-/Reverse-Zufall), **Ext In** (Echtzeit-Granular auf den Eingang, auf allen vier Spuren)
- Region-Wahl All · 1/2 · 1/4 · 1/8 · 1/16 · Random, Klick in die Wellenform setzt die Region, Grid rastet ein; Reverse
- **Freeze**: spektrales Einfrieren (Phase-Vocoder, FFT 2048, 75 % Überlappung), pegelrichtig
- **Live-Aufnahme**: Rec startet auf der nächsten Eins, Länge = Bars, gleichleistungs-Crossfade am Loop-Punkt, Latenz-Offset (`rec_offset_ms`), Quelle Eingang / Mix / Bus2; **Overdub** mit Feedback 50–100 %; Aufnahmen landen automatisch als WAV 24 Bit im LiveREC-Ordner
- **Follow Actions**: nach 1–16 Zyklen Next / Prev / First / Random / Other, Wechsel immer auf der Eins
- Kanalzug: Mono, 12-dB-Hochpass (ZDF-SVF), Distortion (tanh mit ADAA-Anti-Aliasing), Volume, Auto-Fade, Solo, XFD (gleichleistung LOP3↔LOP4), Routing Mix/Bus2
- Master: Volume, „Warm“-Sättigung, zweiter Stereo-Ausgang BUS2
- Audio-Thread echtzeitsicher: keine Allokationen, keine Locks, Samples werden lock-frei übergeben und auf dem Message-Thread freigegeben

**Bedienung**
- Datei laden: Folder1/Folder2-Menü oder Datei auf die Wellenform ziehen; Bars wird automatisch passend gesetzt
- ● = Rec (Rechtsklick: Quelle, Overdub-Feedback) · **D** = Overdub · **F** = Freeze · Pitch/Stretch = Sync-Art · Follow-Menü (Rechtsklick: Anzahl Zyklen)
- Leertaste = Start/Stopp, Doppelklick auf Regler = Standardwert, Alt + Ziehen = Feinjustage

Sample-Ordner (Standard): `~/Music/TORQUISE/Audio1`, `Audio2`, `LiveREC` – über „Ordner wählen …“ im Menü änderbar.

Noch nicht klingend: Effekte EFX1/2 und Master-Effekte (Meilenstein 4).

## Bauen auf dem Mac

Voraussetzungen: Xcode (oder Command Line Tools) und CMake ≥ 3.22 (`brew install cmake`). JUCE 8 wird beim ersten Konfigurieren automatisch geladen.

```bash
git clone https://github.com/B3L3KTRON/tourquise.git
cd tourquise
cmake -B build -G Xcode
cmake --build build --config Release --target Torquise_Standalone
open build/Torquise_artefacts/Release/Standalone/TORQUISE.app
```

Ohne Xcode-Generator geht auch `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j`.

Alternativ baut GitHub Actions bei jedem Push automatisch eine Universal-App (Apple Silicon + Intel): **Actions → Build macOS → Artifacts → TORQUISE-macOS**. Da die App nur ad-hoc signiert ist, beim ersten Start Rechtsklick → *Öffnen*.

## Tests

```bash
cmake -B build-tests -DTORQUISE_BUILD_TESTS=ON
cmake --build build-tests --target TorquiseTests
./build-tests/TorquiseTests_artefacts/Release/TorquiseTests ~/Desktop/torquise-test-audio
```

Rendert die Engine offline und prüft u. a. NaN/Inf, Klicks, Tempo-Lock, Stretch ohne Kammfilter-Auslöschung, Freeze-Pegel, Aufnahmelänge und -Timing, Overdub. Die WAV-Dateien zum Anhören landen im angegebenen Ordner.

## Projektaufbau

```
Source/
  Core/      Parameter-Registry, Master-Takt, Pattern-Speicher
  Engine/    LoopTrack (Engines, Freeze, Aufnahme, Kanalzug), Sample-Übergabe, Sample-Bibliothek, DSP-Bausteine
  UI/        LookAndFeel (Farb-CI), Widgets, Module, Hauptansicht
  PluginProcessor.*  Audio-Engine
  PluginEditor.*     Fenster, Skalierung, Tastatur
Resources/logo/      Logo, Icon, Schriftzug (SVG) + Generator-Skript
Tests/               Offline-Engine-Tests
docs/SPEC.md         Produktspezifikation
```

## Rechtliches

TORQUISE ist eine eigenständige Neuentwicklung. Es enthält keinen Code und keine Grafiken aus cyan/n; Funktionsumfang und Bedienkonzept sind vom Original inspiriert. cyan/n ist ein Werk von Katsuhiro Chiba (audiooo.com).
