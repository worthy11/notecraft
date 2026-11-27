# NoteCraft — scenariusz demonstracji (ok. 5–9 min)

## 1. Start (30 s)

1. Uruchom `.\build\Debug\NoteCraft.exe`.
2. Wskaż okno: toolbar, piano roll z podpisami nut (C5, D5…), mikser ADSR/Volume.
3. Odtwórz demo melodię: **Play** → playhead → **Pause** / **Stop**.

## 2. Edycja piano roll (2 min)

1. LPM na siatce — dodaj nutę; przeciągnij; prawa krawędź — zmień długość (kursor ↔).
2. PPM (trzymaj) — wymazuj nuty; pokaż krótką animację znikania.
3. Scroll / Shift+scroll / Ctrl+scroll — pion, czas, zoom.

## 3. Ścieżki instrumentów i mikser (1–2 min)

1. Demo ma 3 ścieżki: Piano (chords), Bass, Synth (melodia) — inne kolory / ghost notes.
2. Przełącz **Piano / Bass / Synth**, edytuj tylko aktywną ścieżkę, odtwórz wszystko naraz.
3. W mikserze zmień **A/D/S/R** i **Vol** aktywnej ścieżki.

## 4. Pliki (1 min)

1. **Menu → Save Project** → `notecraft_project.json`.
2. Zmień nuty, **Open Project** — przywrócenie stanu.
3. **Export MIDI** / **Import MIDI** (opcjonalnie otwórz `.mid` w innym programie).

## 5. Pomoc i AI (30–60 s)

1. **Menu → Help** — skróty w aplikacji.
2. Wspomnij README: budowa, obsługa, sekcja **Wykorzystanie AI**.

## Checklist przed prezentacją

- [ ] `cmake --build --preset debug` przechodzi
- [ ] `ctest --test-dir build -C Debug --output-on-failure` przechodzi
- [ ] Dźwięk działa (głośność systemu)
- [ ] Demo song ładuje się przy starcie
