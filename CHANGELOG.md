# Changelog

## 0.3.0 – Meilenstein 3: Slicer und Drums
- RCY-Engine: 16 Slices (Grid oder automatische Transienten-Erkennung, Nulldurchgang-Snap), 32 Steps, 6 Spuren, Glide, Hüllkurve, Filter, Roll
- ETR-Engine: 7 Synth-Stimmen + Accent, Sample-Modus pro Reihe, Kits, S Rate, Tone, Soft Attack, Choke CH→OH, Headroom-Staffelung
- Parameter-Locks, Wahrscheinlichkeit, Bedingungen, Ratchets, Velocity, Fill
- Euklidische Rhythmen, MIDI-Out pro Drum-Reihe
- 11 Pattern-Speicher pro Sequencer mit Undo, Copy/Paste, Speicherung im Projekt
- Voice-Editor (ETR), Step-Menüs, P-Lock-Anzeige in der Kopfzeile
- UTF-8-Beschriftungen (Umlaute, Sonderzeichen) korrigiert
- 50 Offline-Tests (u. a. Slice-Genauigkeit ≤ 3 ms, Bedingungen, Ratchets, MIDI-Noten, Kits)

## 0.2.0 – Meilenstein 2: Loop-Spuren
- LOP1–4 klingen: Normal (Pitch/Stretch-Sync), Grain, Drill, Ext In (alle Spuren)
- WSOLA-Time-Stretch, Hermite-Interpolation, 5-ms-Declick bei Sprüngen
- Spektrales Freeze
- Quantisierte Live-Aufnahme mit Crossfade, Latenz-Offset, Overdub mit Feedback, Quelle Eingang/Mix/Bus2
- Follow Actions, Sample-Ordner, Hintergrund-Laden mit band-begrenzter Abtastraten-Wandlung
- Kanalzug: Mono, Hochpass, ADAA-Distortion, Auto-Fade, Solo, XFD, Mix/Bus2-Routing; Master-Warm, BUS2-Ausgang
- Wellenform mit Region, Playhead, Aufnahme-Status; echte Pegelanzeigen
- Offline-Engine-Tests (`TORQUISE_BUILD_TESTS`)

## 0.1.0 – Meilenstein 1: Fundament
- Komplette Oberfläche im Original-Raster, skalierbar, Vektor-Grafik
- Parameter-Registry, Master-Takt mit Shuffle, Metronom
- RCY-Step-Spuren und ETR-Pattern editierbar
