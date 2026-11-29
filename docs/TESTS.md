# NoteCraft — testy

Projekt używa **Catch2 v3** (`Catch2::Catch2WithMain`). Wszystkie pliki z `tests/` są składane w jeden executable `notecraft_tests`, a poszczególne przypadki są automatycznie rejestrowane w CTest przez `catch_discover_tests`.

Testy są **jednostkowe i integracyjne** — nie uruchamiają GUI ani prawdziwego wyjścia dźwięku przez kartę (playback renderuje próbki do bufora w pamięci).

---

## Uruchamianie

### Wymagania

Najpierw skonfiguruj i zbuduj projekt (jak w `README.md`):

```powershell
cmake --preset default
cmake --build --preset debug
```

### Cały zestaw (CTest)

```powershell
ctest --test-dir build -C Debug --output-on-failure
```

- `--test-dir build` — katalog buildu z presetu
- `-C Debug` — konfiguracja (Visual Studio multi-config)
- `--output-on-failure` — wypisz stdout/stderr przy padniętym teście

### Bezpośrednio przez Catch2

```powershell
.\build\Debug\notecraft_tests.exe
```

Filtrowanie po tagu lub nazwie:

```powershell
.\build\Debug\notecraft_tests.exe "[music]"
.\build\Debug\notecraft_tests.exe "[audio][envelope]"
.\build\Debug\notecraft_tests.exe "MIDI export and import round trip"
```

Lista testów bez uruchamiania:

```powershell
.\build\Debug\notecraft_tests.exe --list-tests
```

### Tagi

Każdy `TEST_CASE` ma tagi w nawiasach kwadratowych, np. `[music][note]`. Pozwala to uruchomić tylko wybraną warstwę:

| Tag             | Plik / obszar                            |
| --------------- | ---------------------------------------- |
| `[music]`       | model nuty, sekwencja, tempo             |
| `[audio]`       | oscylator, ADSR, voice, synth, pitch→Hz  |
| `[instruments]` | presety Piano / Bass / Synth             |
| `[playback]`    | sequencer, play/pause/stop, BPM, loop    |
| `[midi]`        | encode/decode/save/load MIDI             |
| `[project]`     | serializacja JSON projektu               |
| `[integration]` | pełny pipeline project → MIDI → playback |

---

## Jak wyglądają testy

Typowy układ (Catch2 3 + C++ modules):

```cpp
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

import notecraft.music;

TEST_CASE("Note validity and end", "[music][note]") {
  const Note note{.start = 480, .pitch = 60, .duration = 240};
  CHECK(note.end() == 720);
  CHECK(note.is_valid());

  SECTION("...") {
    // warianty w obrębie tego samego setupu
  }
}
```

- `TEST_CASE` — jeden scenariusz; nazwa + tagi.
- `SECTION` — podscenariusze (Catch2 uruchamia je osobno z tym samym setupem).
- `CHECK` — asercja miękka (test idzie dalej po failu).
- `REQUIRE` — asercja twarda (przerywa case przy failu).
- `Approx` / `.margin` / `.epsilon` — porównania floatów.

Testy MIDI/project często używają katalogu tymczasowego (`std::filesystem::temp_directory_path()`), zapisują plik, wczytują go i na końcu robią `remove_all`.

---

## Pliki testowe

### `tests/music_tests.cpp` — model muzyczny

Moduł: `notecraft.music`.

| Test case                               | Tag                 | Co sprawdza                                                                                                                                              |
| --------------------------------------- | ------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Note validity and end                   | `[music][note]`     | `end() = start + duration`; `is_valid()` odrzuca ujemny start, zerowy duration, pitch poza 0–127, velocity poza 1–127, track poza 0–2; akceptuje granice |
| Notes are ordered by start, then pitch  | `[music][note]`     | operator porównania nut (`<=>`) — najpierw czas, potem pitch                                                                                             |
| Sequence add, find, update and remove   | `[music][sequence]` | pusta sekwencja; unikalne ID; `length`; odrzucanie nieprawidłowych nut; `find` / `update` / `remove`; ID nie są reuse’owane; `clear`                     |
| Sequence time queries                   | `[music][sequence]` | `sorted()`; `notes_at` / `notes_between` przy nakładających się nutach                                                                                   |
| Tempo converts between ticks and time   | `[music][tempo]`    | domyślne 120 BPM → beat = 0,5 s; `to_seconds` / `to_ticks` (także przy 60 BPM)                                                                           |
| Tempo clamps and ignores invalid values | `[music][tempo]`    | clamp do min/max BPM; NaN i infinity nie psują aktualnej wartości                                                                                        |

**Pokrywane funkcjonalności:** nuta, ticki, sekwencja, tempo BPM — fundament piano rolla i odtwarzania.

---

### `tests/audio_tests.cpp` — silnik dźwięku

Moduł: `notecraft.audio`.

| Test case                                             | Tag                   | Co sprawdza                                                                                                                                     |
| ----------------------------------------------------- | --------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------- |
| Pitch to frequency                                    | `[audio]`             | A4 (69) = 440 Hz; ±oktawa = ×2 / ÷2; C4 ≈ 261,63 Hz                                                                                             |
| Oscillator waveforms                                  | `[audio][oscillator]` | sine/square/saw przy znanym sample rate (1000 Hz, 250 Hz → łatwe wartości próbek); próbki w [−1, 1]                                             |
| Oscillator ignores invalid input                      | `[audio][oscillator]` | ujemna / zerowa / NaN częstotliwość jest ignorowana; `sample_rate ≤ 0` → 0                                                                      |
| Envelope goes through ADSR stages                     | `[audio][envelope]`   | Idle → Attack → Decay → Sustain → Release → Idle; poziomy w punktach czasu                                                                      |
| Envelope edge cases                                   | `[audio][envelope]`   | zerowe A/D/R (natychmiastowy skok); `note_off` w Idle; clamp/ignore złych parametrów; `reset`                                                   |
| render_tone produces a bounded tone with release tail | `[audio]`             | długość ≈ hold + release; peak w zakresie amplitudy; końcówka bliska ciszy; złe argumenty → pusty wektor; gain > 1 jest clampowany              |
| Voice plays, releases and dies                        | `[audio][voice]`      | start → aktywny głos z kluczkiem; amplituda = gain × velocity; release kończy po czasie R; `kill` natychmiast                                   |
| Synth mixes voices and steals the oldest              | `[audio][synth]`      | polifonia i miks (`tanh`); `note_off` / `release_all`; retrigger tego samego key; limit głosów + steal; brak clippingu PCM; clamp `master_gain` |

**Pokrywane funkcjonalności:** przeliczanie pitch→Hz, oscylator (3 fale), ADSR, pojedynczy głos, syntezator polifoniczny i render PCM.

---

### `tests/instruments_tests.cpp` — presety

Moduł: `notecraft.instruments`.

| Test case                                    | Tag             | Co sprawdza                                                                                                     |
| -------------------------------------------- | --------------- | --------------------------------------------------------------------------------------------------------------- |
| Instrument presets                           | `[instruments]` | nazwy Piano / Bass / Synth; waveform (Sine / Saw / Square); gain ∈ (0, 1], sustain ∈ [0, 1]                     |
| Instrument rendering matches the synthesizer | `[instruments]` | `render(pitch)` ≡ `render(frequency)` dla A4; wynik identyczny z `audio::render_tone` z tymi samymi parametrami |
| Different instruments sound different        | `[instruments]` | bufory Piano i Synth dla tego samego pitchu różnią się                                                          |

**Pokrywane funkcjonalności:** konstrukcja presetów i spójność renderowania z warstwą audio.

---

### `tests/playback_tests.cpp` — odtwarzanie sekwencji

Moduł: `notecraft.playback` (głównie `Sequencer`, bez SFML streamu / `Player`).

Helpery budują sekwencję: akord 3 nut (2 beaty) + nuta solo, BPM 120, instrument Synth.

| Test case                                     | Tag          | Co sprawdza                                                             |
| --------------------------------------------- | ------------ | ----------------------------------------------------------------------- |
| make_events orders note offs before note ons  | `[playback]` | 8 zdarzeń; na styku nut `NoteOff` przed `NoteOn`; rosnący czas          |
| Stopped sequencer is silent                   | `[playback]` | stan Stopped → same zera w buforze; pozycja 0                           |
| Playback follows the tempo                    | `[playback]` | po 0,1 s ≈ 96 ticków i 3 głosy; po ~1 s przejście na nutę solo (1 głos) |
| Playback stops at the end of the song         | `[playback]` | po końcu → Stopped, pozycja 0, cisza                                    |
| Pause holds the position and resume continues | `[playback]` | Pause zamraża ticki i zwalnia głosy; Play wznawia od miejsca            |
| Stop rewinds to the beginning                 | `[playback]` | Stop → pozycja 0; Pause w Stopped nic nie zmienia                       |
| Looping restarts the song                     | `[playback]` | po przejściu końca nadal Playing, pozycja blisko startu, znów ≥ 3 głosy |
| Seek jumps and restarts held notes            | `[playback]` | seek w środek akordu → 3 głosy; ujemny seek → 0                         |
| BPM changes the playback speed                | `[playback]` | przy 60 BPM 1 s audio = 480 ticków                                      |
| Editing the sequence while playing            | `[playback]` | `set_sequence` w trakcie gry; nadal Playing i aktywny głos              |
| Empty sequence stops immediately              | `[playback]` | Play na pustej sekwencji → Stopped                                      |
| Instrument can be changed                     | `[playback]` | aktywny track + `set_instrument` (Bass / Saw)                           |
| Tracks use their own instruments              | `[playback]` | `InstrumentSet` Piano/Bass/Synth; wybór tracku 2 → Square               |

**Pokrywane funkcjonalności:** eventy NoteOn/Off, Play/Pause/Stop, loop, seek, BPM, wiele ścieżek/instrumentów, synchronizacja czasu z sample rate.

---

### `tests/midi_tests.cpp` — import / eksport MIDI

Moduł: `notecraft.midi`.

| Test case                                     | Tag      | Co sprawdza                                                                                          |
| --------------------------------------------- | -------- | ---------------------------------------------------------------------------------------------------- |
| MIDI export has a valid header                | `[midi]` | nagłówek `MThd` (format 0, 1 track, 480 PPQN), chunk `MTrk`, meta tempo, koniec tracku `FF 2F 00`    |
| MIDI export and import round trip             | `[midi]` | encode → decode zachowuje nuty i BPM; pusta sekwencja też                                            |
| MIDI files are saved and loaded from disk     | `[midi]` | `save` / `load` w temp; błędy `CannotOpen` / `CannotWrite`                                           |
| MIDI import handles files from other programs | `[midi]` | format 1, wiele tracków, running status, SysEx, meta tekst, CC, program change → poprawne nuty i BPM |
| MIDI import closes notes left open            | `[midi]` | NoteOn bez NoteOff → nuta domknięta na końcu (duration 480 w fixture)                                |
| MIDI import reports errors                    | `[midi]` | NotMidi, Corrupted (ucięty / zły stream), Unsupported (format 2, SMPTE)                              |
| MIDI import never crashes on cut files        | `[midi]` | każdy prefix poprawnego pliku → błąd, bez crasha                                                     |
| MIDI errors have descriptions                 | `[midi]` | `describe(Error)` niepusty dla wszystkich wariantów                                                  |

**Pokrywane funkcjonalności:** Standard MIDI File, odporność na uszkodzone dane, I/O plików.

---

### `tests/project_tests.cpp` — zapis projektu JSON

Moduł: `notecraft.project` (Boost.JSON).

| Test case                                    | Tag         | Co sprawdza                                                                                                            |
| -------------------------------------------- | ----------- | ---------------------------------------------------------------------------------------------------------------------- |
| Default instruments                          | `[project]` | `default_instruments()` → Piano / Bass / Synth                                                                         |
| Project JSON round trip                      | `[project]` | `to_json` → `from_json`: BPM, nuty z trackami, zmodyfikowane ADSR/gain/waveform, `instrument_index`                    |
| Project files are saved and loaded from disk | `[project]` | `save` / `load`; `CannotOpen`, `CannotWrite`, `InvalidJson` (śmieciowy plik)                                           |
| Project loading rejects invalid data         | `[project]` | zły JSON; brak pól; zły format; wersja 99 → `UnsupportedVersion`; pitch poza zakresem; zły waveform / instrument index |
| Project errors have descriptions             | `[project]` | `describe` dla wszystkich `Error`                                                                                      |

**Pokrywane funkcjonalności:** serializacja utworu + presetów, walidacja i obsługa błędów pliku projektu.

---

### `tests/integration_tests.cpp` — pipeline end-to-end

Moduły: `project` + `midi` + `playback`.

| Test case                          | Tag             | Co sprawdza                                                                                                                                                                                     |
| ---------------------------------- | --------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Project → MIDI → playback pipeline | `[integration]` | zapis projektu JSON → odczyt → eksport MIDI → import MIDI → `Sequencer` z instrumentami z projektu → Play do Stopped; liczba próbek ≈ czas utworu × sample rate; peak > 1000 (naprawdę coś gra) |

**Pokrywane funkcjonalności:** integracja warstw „jak w aplikacji”: projekt → wymiana MIDI → synteza audio, bez GUI.

---

## Mapowanie: funkcjonalność aplikacji → testy

| Funkcjonalność (FEATURES / README)   | Główne pliki testów                          |
| ------------------------------------ | -------------------------------------------- |
| Piano roll — model nuty, czas, pitch | `music_tests.cpp`                            |
| Tempo / BPM                          | `music_tests.cpp`, `playback_tests.cpp`      |
| Oscylator, fale                      | `audio_tests.cpp`                            |
| ADSR                                 | `audio_tests.cpp`                            |
| Presety Piano / Bass / Synth         | `instruments_tests.cpp`, `project_tests.cpp` |
| Syntezator / polifonia               | `audio_tests.cpp`, `playback_tests.cpp`      |
| Play / Pause / Stop / loop / seek    | `playback_tests.cpp`                         |
| Ścieżki i instrumenty                | `playback_tests.cpp`                         |
| Import / eksport MIDI                | `midi_tests.cpp`, `integration_tests.cpp`    |
| Zapis / odczyt projektu              | `project_tests.cpp`, `integration_tests.cpp` |
| Pełny łańcuch                        | `integration_tests.cpp`                      |

**Czego testy nie pokrywają bezpośrednio:** warstwy GUI (piano roll SFML, control panel, klawiatura komputerowa, Help). Te elementy są weryfikowane ręcznie / w demo; logika pod spodem (sekwencja, audio, I/O) jest w Catch2.

---

## Budowa w CMake

Fragment `CMakeLists.txt`:

- target `notecraft_tests` linkuje biblioteki: `notecraft_music`, `notecraft_audio`, `notecraft_instruments`, `notecraft_playback`, `notecraft_midi`, `notecraft_project` oraz `Catch2::Catch2WithMain`
- `include(CTest)` + `catch_discover_tests(notecraft_tests)` — każdy `TEST_CASE` staje się osobnym testem CTest

Po udanym buildzie binary: `build/Debug/notecraft_tests.exe` (Windows / preset Debug).
