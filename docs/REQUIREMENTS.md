## Idea projektu

NoteCraft to aplikacja desktopowa: piano roll, presety instrumentów, odtwarzanie, obsługa plików MIDI i zapis projektu.

**Wkład własny:**

- `src/audio/envelope.cpp` — obwiednia ADSR
- moduł `notecraft.instruments` (`instruments.cppm`, `instrument.cpp`) — presety Piano / Bass / Synth i renderowanie tonu
- moduł `notecraft.music` (`music.cppm`, `tempo.cpp`, `sequence.cpp`) — nuta, tempo (BPM), sekwencja nut
- testy powyższych feature’ów: m.in. `tests/music_tests.cpp`, `tests/instruments_tests.cpp`, testy ADSR w `tests/audio_tests.cpp`

**AI wykorzystano przy**:

- syntezatorze
- oscylatorze
- audio engine
- GUI
- obsłudze MIDI
- modułach `playback` i `project`

## Zewnętrzna biblioteka

Projekt używa **SFML** (okno, GUI, wyjście audio). Zależność jest w `vcpkg.json` / CMake i opisana w `README.md`.

## Pomoc w aplikacji

W GUI znajduje się sekcja **Menu → Help**, czyli panel z instrukcją obsługi piano rolla, klawiatury i plików.

## Kod w repozytorium

Kod jest w publicznym repozytorium GitHub: [https://github.com/worthy11/notecraft](https://github.com/worthy11/notecraft).

## Testy

Testy jednostkowe i integracyjne z wykorzystaniem **Catch2**. Obejmują m.in. moduł music, envelope i instrumenty, playback, MIDI, project oraz pipeline integracyjny.

## Biblioteka Boost

**Boost.JSON** służy do serializacji projektu (`src/project/`).

## Zagadnienia z zajęć

W projekcie wykorzystano zagadnienia takie jak:

1. **Moduły**: projekt podzielony jest na moduły, np. instrumenty (`instruments.cppm`) i model muzyczny (`music.cppm`).
2. `std::expected` : zamiast wyjątków przy I/O zwracany jest wynik albo błąd, np.:
   - `midi::load` / `midi::decode`: `std::expected<music::Sequence, Error>` (`midi.cppm`, `midi_reader.cpp`)
   - `project::load` / `project::from_json`: `std::expected<Project, Error>` (`project.cppm`, `project.cpp`)
   - w GUI: `if (!loaded) show_error(midi::describe(loaded.error()));` (`main_window.cpp`)
3. **Ranges**: algorytmy wykorzystujące zakresy zamiast iteratorów:
   - `std::ranges::sort` / `find_if` / `copy_if` na sekwencji nut (`sequence.cpp`)
   - `std::ranges::stable_sort` zdarzeń NoteOn/NoteOff (`sequencer.cpp`, `midi_writer.cpp`)
   - `std::ranges::min_element` / `count_if` przy wyborze głosu w syntezatorze (`synth.cpp`)
