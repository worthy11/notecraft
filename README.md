# NoteCraft

Aplikacja desktopowa do tworzenia melodii (uproszczony fragment DAW). Użytkownik układa nuty w piano rollu, wybiera instrument, ustawia tempo i odtwarza muzykę na żywo. Dźwięk generuje własny syntezator (SFML służy do okna/GUI oraz wyjścia audio).

**Wersja alfa** — zintegrowane: model muzyczny, audio/ADSR, playback, piano roll, mikser, MIDI, zapis projektu, testy.

## Obsługa

| Akcja | Opis |
| --- | --- |
| Play / Pause / Stop | Odtwarzanie sekwencji |
| BPM +/- | Tempo |
| Piano / Bass / Synth | Aktywna ścieżka (każda ma własną melodię) |
| Mixer | ADSR + Volume aktywnej ścieżki |
| LPM | Dodaj / przesuń nutę; prawa krawędź = resize |
| PPM (trzymaj) | Usuwaj nuty pod kursorem |
| Scroll | Pion; **Shift+scroll** czas; **Ctrl+scroll** zoom |
| Menu | Save/Open projektu, Export/Import MIDI, **Help** |

W aplikacji: **Menu → Help**. Domyślne pliki: `notecraft_project.json`, `notecraft_export.mid`. Start z argumentem: `NoteCraft.exe sciezka.json` lub `.mid`.

Scenariusz prezentacji: [`docs/DEMO.md`](docs/DEMO.md).

## Piano roll

Edytor melodii na siatce czas × wysokość. Klawiatura po lewej z podpisami (C5, D5…). Dodawanie, przesuwanie, usuwanie nut oraz zoom/scroll.

![Piano roll w FL Studio — nuty na siatce z klawiaturą i velocity](docs/figures/piano_roll.jpg)

_Przykład piano rolla w FL Studio: nuty na siatce, klawiatura po lewej, velocity na dole._

## Syntezator i instrumenty

Własny silnik audio: sinusoida, prostokąt, piła. Presety Piano, Bass, Synth z ADSR i głośnością.

![Interfejs syntezatora FLEX — preset, makra, filtry i obwiednie](docs/figures/flex_synth.jpg)

_Przykład panelu syntezatora FLEX w FL Studio: wybór presetu oraz parametry brzmienia (filtry, obwiednie, efekty)._

## Odtwarzanie

Polifonia, miksowanie, Play / Pause / Stop, synchronizacja BPM i playhead na piano rollu.

![Kontrola odtwarzania i tempo BPM w FL Studio](docs/figures/play_pause_bpm.png)

_Kontrola odtwarzania i tempa w FL Studio: Play/Pause oraz BPM._

## Pliki MIDI i projekty

- **MIDI** — import/eksport (`.mid` / `.midi`)
- **Projekt** — zapis/odczyt nut, tempa i instrumentów (JSON)

![Okno eksportu / renderingu w FL Studio](docs/figures/export.jpg)

_Przykład eksportu projektu w FL Studio: wybór trybu, formatu wyjściowego i jakości._

## Wykorzystanie AI

Wstępny brainstorming i dopracowanie tematu, podział implementacji na kroki i przypisanie do osób w zespole: model GPT-6 Luna ([ChatGPT](https://chatgpt.com/)). Link do konwersacji: [share/6af2189c-ce94-83ed-8eb1-41969f292c77](https://chatgpt.com/share/6af2189c-ce94-83ed-8eb1-41969f292c77).

Przy implementacji kodu (GUI, audio, dokumentacja) wykorzystywany był też asystent AI w edytorze Cursor.

## Uruchomienie (dev)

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

Zależności w [`vcpkg.json`](vcpkg.json) — vcpkg doinstaluje je przy configure.

**Cursor / VS Code:** preset **Windows x64 + vcpkg**, Build.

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
