# NoteCraft

Aplikacja desktopowa do tworzenia melodii (uproszczony fragment DAW). Użytkownik układa nuty w piano rollu, wybiera instrument, ustawia tempo i odtwarza muzykę na żywo. Dźwięk generuje własny syntezator; SFML odpowiada za okno, GUI i wyjście audio.

![Okno NoteCraft — toolbar, piano roll i mikser](docs/figures/overview.png)

## Funkcjonalności

### Piano roll

Edytor melodii na siatce czas × wysokość dźwięku. Po lewej klawiatura z podpisami nut (np. C5). Można dodawać, przesuwać i usuwać nuty oraz zmieniać ich długość.

![Klawiatura piano rolla z podpisami nut](docs/figures/piano_roll.png)

### Ścieżki i instrumenty

Trzy niezależne ścieżki z presetami: **Piano**, **Bass**, **Synth**. Każda ma własną melodię i brzmienie (kształt fali, ADSR, głośność). Mikser pozwala regulować Attack / Decay / Sustain / Release oraz Volume aktywnej ścieżki.

![Mikser Piano — ADSR i Volume](docs/figures/mixer.png)

### Odtwarzanie

Polifoniczny syntezator z Play / Pause / Stop, zmianą BPM i playheadem na piano rollu. Podgląd dźwięku z klawiatury komputerowej (układ FL-style) oraz kliknięcia w klawisze na piano rollu.

![Przyciski Play, Pause i Stop](docs/figures/playback.png)

### MIDI i projekty

- **MIDI** — import i eksport (`.mid` / `.midi`); import trafia na aktywną ścieżkę
- **Projekt** — zapis i odczyt nut, tempa oraz parametrów instrumentów (JSON)

Menu Save/Open/Export/Import otwiera natywne okno plików Windowsa. Można też uruchomić z argumentem: `NoteCraft.exe sciezka.json` lub `.mid`.

W katalogu [`assets/`](assets/) jest przykładowa melodia — `megalovania.json` — którą można wczytać jako projekt (Menu → Open Project albo `NoteCraft.exe assets\megalovania.json`).

![Menu — Save/Open projektu, Export/Import MIDI](docs/figures/files.png)

### Pomoc w aplikacji

**Menu → Help** — panel z instrukcją obsługi piano rolla, klawiatury i plików.

## Obsługa

| Akcja                  | Opis                                              |
| ---------------------- | ------------------------------------------------- |
| Play / Pause / Stop    | Odtwarzanie sekwencji                             |
| BPM +/-                | Tempo                                             |
| Piano / Bass / Synth   | Aktywna ścieżka                                   |
| Mixer                  | ADSR + Volume aktywnej ścieżki                    |
| LPM                    | Dodaj / przesuń nutę; prawa krawędź = resize      |
| LPM + przeciągnięcie   | Zaznaczanie nut (ramka)                           |
| Ctrl+LPM na nucie      | Dopisz / odejmij z zaznaczenia                    |
| Ctrl+C / X / V         | Kopiuj / wytnij / wklej                           |
| Ctrl+A / Delete        | Zaznacz wszystkie / usuń zaznaczenie              |
| PPM (trzymaj)          | Usuwaj nuty pod kursorem                          |
| Scroll                 | Pion; **Shift+scroll** czas; **Ctrl+scroll** zoom |
| `-` / `=` (lub numpad) | Oktawa klawiatury komputerowej w dół / w górę     |
| Menu                   | Save/Open projektu, Export/Import MIDI, Help      |

## Uruchomienie

Wymagania: Windows, Visual Studio 2022 (workload C++), CMake ≥ 3.28, Git, [vcpkg](https://github.com/microsoft/vcpkg).

### 1. vcpkg

```powershell
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
```

```powershell
[Environment]::SetEnvironmentVariable("VCPKG_ROOT", "C:\vcpkg", "User")
```

### 2. Konfiguracja i build

Zależności są w [`vcpkg.json`](vcpkg.json) — vcpkg doinstaluje je przy configure (SFML, Boost.JSON, Catch2).

**Cursor / VS Code:** preset **Windows x64 + vcpkg**, potem Build.

**Terminal:**

```powershell
cmake --preset default
cmake --build --preset debug
.\build\Debug\NoteCraft.exe
```

### 3. Testy

```powershell
ctest --test-dir build -C Debug --output-on-failure
```

**Uwaga (MSYS2):** jeśli `where.exe cmake` wskazuje najpierw `C:\msys64\ucrt64\bin\cmake.exe`, vcpkg może wywalić się na `zlib` (`RC1107`). Ustaw `C:\Program Files\CMake\bin` wyżej w PATH albo usuń `msys64\ucrt64\bin` z PATH przy budowaniu NoteCraft.

## Wykorzystanie AI

Wstępny brainstorming tematu i podział pracy w zespole: ChatGPT. Link do konwersacji: [share/6af2189c-ce94-83ed-8eb1-41969f292c77](https://chatgpt.com/share/6af2189c-ce94-83ed-8eb1-41969f292c77).

Przy implementacji kodu używany był też asystent AI w edytorze Cursor, głównie przy:

- syntezatorze, oscylatorze i audio engine
- GUI
- obsłudze plików MIDI
- modułach `playback` i `project`
- dokumentacji projektu

Wkład własny: ADSR (`envelope.cpp`), moduł `instruments`, moduł `music` (nuta, tempo, sekwencja) oraz testy tych feature’ów.
