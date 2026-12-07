# TORQUISE

**Improvisational sample looper for macOS** – ein moderner Neubau des legendären Max/MSP-Loopers *cyan/n* (Katsuhiro Chiba, audiooo, 2003–2008) als native App in C++/JUCE.

Slice-Sequencer (RCY), vier Loop-/Granular-Spuren (LOP1–4), Drum-Machine (ETR), zwei Send-Effekte mit 13 Algorithmen, Master-Kette und Recorder – alles live veränderbar, ohne die Wiedergabe zu stoppen.

## Stand: Meilenstein 1 – Fundament und Oberfläche

- Komplettes Fenster im Original-Raster (1014 × 700), skalierbar 75–200 %, alles als Vektor gezeichnet (Retina-scharf)
- Parameter-Registry mit den Parameternamen des Originals (`lop1_volume`, `rcy1_tune` …) – Grundlage für Preset-/MIDI-Import
- Sample-genauer Master-Takt: Bpm, Steps, Shuffle, Run, Metronom-Click
- Editierbare RCY-Step-Spuren (Step, Slice, Pitch, Filter, Roll, Reverse) und ETR-Pattern (8 Stimmen × 16 Steps), mit Lauflicht
- LOP-Modi (Normal / Grain / Drill / Ext In) und Effekt-Typen beschriften ihre Regler automatisch um
- Leertaste = Start/Stopp
- Standalone-App, AU und VST3 aus einer Codebasis

Die Klangerzeugung (Loops, Slicer, Drums, Effekte) folgt in Meilenstein 2–4. Vollständige Spezifikation und Roadmap: siehe `docs/SPEC.md`.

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

## Projektaufbau

```
Source/
  Core/      Parameter-Registry, Master-Takt, Pattern-Speicher
  UI/        LookAndFeel (Farb-CI), Widgets, Module, Hauptansicht
  PluginProcessor.*  Audio-Engine
  PluginEditor.*     Fenster, Skalierung, Tastatur
Resources/logo/      Logo, Icon, Schriftzug (SVG) + Generator-Skript
docs/SPEC.md         Produktspezifikation
```

## Rechtliches

TORQUISE ist eine eigenständige Neuentwicklung. Es enthält keinen Code und keine Grafiken aus cyan/n; Funktionsumfang und Bedienkonzept sind vom Original inspiriert. cyan/n ist ein Werk von Katsuhiro Chiba (audiooo.com).
