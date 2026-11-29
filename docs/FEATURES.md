# NoteCraft — szczegółowy opis funkcjonalności

Dokument opisuje, jak działają poszczególne elementy aplikacji: piano roll, model nuty, wysokość dźwięku (C4, C5…), presety instrumentów, oscylator, syntezator, obwiednia ADSR oraz powiązane elementy (tempo, odtwarzanie, MIDI, projekt).

---

## 1. Model muzyczny (nuta, sekwencja, tempo)

Zanim nuta pojawi się na piano rollu albo w głośniku, istnieje jako dane w module `notecraft.music`.

### 1.1. Nuta (`Note`)

Każda nuta ma pola:

| Pole | Znaczenie | Zakres / domyślna wartość |
|------|-----------|---------------------------|
| `start` | moment rozpoczęcia na osi czasu | tick ≥ 0 |
| `pitch` | wysokość dźwięku (numer MIDI) | 0–127, domyślnie 60 (C4) |
| `duration` | długość trwania | tick > 0, domyślnie 480 (jedna ćwierćnuta) |
| `velocity` | „siła” uderzenia (wpływa na głośność) | 1–127, domyślnie 100 |
| `track` | ścieżka / instrument | 0–2 (Piano / Bass / Synth) |

Czas końca nuty: `end() = start + duration`.

### 1.2. Tick — jednostka czasu w sekwencji

Czas w edytorze **nie jest mierzony w sekundach**, tylko w **tickach**.

- Stała projektu: `ticks_per_beat = 480` — jeden beat (ćwierćnuta przy metrum 4/4) = 480 ticków.
- Dzięki temu długość nuty i pozycja na siatce są niezależne od BPM: zmiana tempa przyspiesza lub spowalnia odtwarzanie, ale nie przesuwa nut na piano rollu.

Przykłady:

| Czas muzyczny | Ticki |
|---------------|-------|
| 1/16 nuty | 120 |
| 1/8 nuty | 240 |
| 1/4 nuty (beat) | 480 |
| cała nuta (4 beaty) | 1920 |

Na piano rollu snapy (przyciąganie) są co **1/16** beaty: `snap = ticks_per_beat / 4 = 120`.

### 1.3. Tempo (BPM)

Klasa `Tempo` trzyma BPM w zakresie 20–300 (domyślnie 120).

- Czas jednego beatu w sekundach: `60 / BPM`.
- Przeliczenie tick → sekundy:  
  `sekundy = (ticki / 480) * (60 / BPM)`.

Przy BPM = 120 jeden beat trwa 0,5 s, więc nuta o długości 480 ticków brzmi pół sekundy (plus ewentualny Release z ADSR).

### 1.4. Sekwencja (`Sequence`)

Kontener nut z identyfikatorami (`NoteId`). Obsługuje dodawanie, usuwanie, aktualizację, wyszukiwanie nut w przedziale czasu oraz długość utworu (koniec najpóźniejszej nuty). Tempo jest częścią sekwencji.

---

## 2. Wysokość dźwięku: pitch, C4, C5 i częstotliwość

### 2.1. Co oznacza numer pitch?

NoteCraft używa standardowej numeracji **MIDI pitch** (0–127):

- Każda kolejna liczba to **półton** wyżej (jak sąsiadujące klawisze na pianinie).
- Dwanaście półtonów = jedna **oktawa** (podwojenie częstotliwości).

Nazwy nut w GUI powstają tak (`pitch_name` w piano rollu):

```text
nazwa = nazwy[pitch % 12] + (pitch / 12)
```

gdzie `nazwy` = `C, C#, D, D#, E, F, F#, G, G#, A, A#, B`.

Przykłady:

| Pitch | Nazwa | Uwagi |
|------:|-------|--------|
| 0 | C0 | najniższy w MIDI |
| 60 | **C4** | „środkowe C” w konwencji MIDI |
| 69 | A4 | **koncertowe A = 440 Hz** (punkt odniesienia) |
| 72 | C5 | oktawa wyżej niż C4 |
| 127 | G9 | najwyższy w MIDI |

Czarne klawisze to pitchy, dla których `pitch % 12` ∈ {1, 3, 6, 8, 10} (C#, D#, F#, G#, A#).

### 2.2. Jak pitch staje się dźwiękiem?

Wzór w `pitch_to_frequency`:

```text
f = 440 * 2^((pitch − 69) / 12)  Hz
```

- Pitch 69 → 440 Hz (A4).
- +12 pitchów → ×2 częstotliwości (oktawa w górę).
- −12 → ÷2 (oktawa w dół).

Przykład: C4 (60) ≈ 261,63 Hz; C5 (72) ≈ 523,25 Hz.

---

## 3. Piano roll — jak jest zbudowany i jak mapuje nuty

Piano roll to edytor 2D: **oś X = czas (ticki)**, **oś Y = wysokość (pitch)**.

### 3.1. Układ widoku

Od lewej:

1. **Klawiatura** (szerokość 72 px) — białe/czarne klawisze z podpisami (np. C5) na białych klawiszach.
2. **Siatka** — poziome „pasma” pitchów + pionowe linie beatów (co 4 beaty jaśniejsza linia = takt przy metrum 4/4).
3. **Scrollbary** — pionowy (zakres pitchów) i poziomy (czas).

Parametry widoku:

| Parametr | Rola | Domyślnie |
|----------|------|-----------|
| `top_pitch_` | najwyższy widoczny pitch (górny rząd) | 84 (C6) |
| `visible_rows_` | liczba widocznych rzędów | 24 |
| `view_start_` | pierwszy widoczny tick (lewa krawędź siatki) | 0 |
| `px_per_beat_` | zoom poziomy (piksele na beat) | 56 (zakres 12–160) |

### 3.2. Położenie nuty na ekranie

Prostokąt nuty (`note_rect`) liczony jest ze wzorów:

**Pozycja X (start w czasie):**

```text
x = lewa_krawędź_siatki
  + (note.start − view_start) * px_per_beat / 480
```

**Szerokość (długość nuty):**

```text
w = note.duration * px_per_beat / 480
```

Im dłuższy `duration`, tym szerszy prostokąt. Im większy zoom (`px_per_beat`), tym szersze i „rozciągnięte” nuty.

**Pozycja Y (wysokość dźwięku):**

```text
y = góra_widoku + (top_pitch − note.pitch) * wysokość_rzędu
```

Wyższy pitch = wyżej na ekranie (mniejszy numer rzędu). Każdy rząd = jeden półton.

### 3.3. Odwrotne mapowanie: klik → nuta

Przy kliknięciu w pustą siatkę:

- `tick_at(x)` — lokalna pozycja X → beats → ticki + `view_start`, potem przyciągnięcie do siatki 1/16.
- `pitch_at(y)` — numer rzędu od góry → `top_pitch − row`.

Nowa nuta dostaje:

- `duration = 480` (jedna ćwierćnuta),
- `velocity = 100`,
- `track = aktywna ścieżka`.

### 3.4. Edycja myszą

| Akcja | Zachowanie |
|-------|------------|
| LPM na pustej siatce | dodaj nutę i od razu tryb przesuwania |
| LPM na nucie | przesuwanie (czas + pitch) |
| LPM na prawej krawędzi nuty (~8 px) | zmiana długości (`duration`) |
| PPM (trzymanie) | usuwanie nut pod kursorem (z krótką animacją zaniku) |
| Scroll | przewijanie pitchów |
| Shift+scroll | przewijanie czasu |
| Ctrl+scroll | zoom poziomy |

Przy przesuwaniu / resize zmiany są snapowane do 120 ticków. Pitch pozostaje w 0–127.

### 3.5. Ścieżki na piano rollu

Są **3 ścieżki** (track 0/1/2). Edytuje się tylko aktywną; pozostałe widać jako półprzezroczyste „ghost” nuty w innych kolorach:

- track 0 (Piano) — niebieski,
- track 1 (Bass) — pomarańczowy,
- track 2 (Synth) — fioletowy.

### 3.6. Playhead

Czerwona pionowa linia pokazuje aktualną pozycję odtwarzania (`Player::position()` w tickach), przeliczoną na X tak samo jak `start` nuty.

### 3.7. Podgląd dźwięku z piano rollu

- Klik / przeciąganie po klawiaturze lub nucie ustawia `mouse_preview_pitch` → syntezator gra podgląd brzmienia aktywnej ścieżki.
- Wciśnięte klawisze klawiatury komputerowej też podświetlają odpowiadające rzędy.

---

## 4. Oscylator — czym jest i jak działa

### 4.1. Idea

**Oscylator** to generator okresowego przebiegu fali o zadanej częstotliwości. W NoteCraft nie ma sampli instrumentów akustycznych — dźwięk powstaje matematycznie, próbka po próbce.

Klasa `Oscillator` trzyma:

- `waveform` — kształt fali,
- `frequency` — częstotliwość w Hz,
- `phase` — fazę w zakresie [0, 1) (ułamek okresu).

### 4.2. Generowanie próbki

Przy każdym wywołaniu `next_sample(sample_rate)`:

1. Obliczana jest wartość fali dla bieżącej fazy (`sample_at`).
2. Faza przesuwa się o `frequency / sample_rate`.
3. Faza jest zawijana modulo 1 (`phase -= floor(phase)`).

Przy `sample_rate = 44100` i `frequency = 440` faza rośnie o ~0,01 na próbkę → 440 pełnych okresów na sekundę.

### 4.3. Kształty fali (`Waveform`)

| Waveform | Wzór (phase ∈ [0,1)) | Charakter brzmienia |
|----------|----------------------|---------------------|
| **Sine** | `sin(2π · phase)` | gładki, „czysty” ton |
| **Square** | `+1` gdy phase &lt; 0,5, inaczej `−1` | ostry, pusty / elektroniczny |
| **Saw** | `2 · phase − 1` | bogaty w harmoniczne, „brzęczący” |

Wartości są w zakresie ok. [−1, 1] (float). Dopiero później mnożone są przez obwiednię i głośność, a na wyjściu skalowane do PCM 16-bit (`±32767`).

---

## 5. Obwiednia ADSR — składowe i znaczenie

Sam oscylator grałby ze stałą głośnością. Prawdziwe instrumenty mają **dynamikę w czasie** — to właśnie robi **obwiednia ADSR** (`Envelope` + struktura `Adsr`).

### 5.1. Co to jest ADSR?

ADSR to klasyczny model głośności nuty w syntezatorach:

```text
poziom
  1 ┤    /\
    │   /  \_________
    │  /             \
  0 ┼─/───────────────\──► czas
      A  D    S        R
```

| Litera | Nazwa | Jednostka w NoteCraft | Znaczenie |
|--------|-------|------------------------|-----------|
| **A** | Attack | sekundy | czas narastania od 0 do pełnej głośności (1.0) po `note_on` |
| **D** | Decay | sekundy | czas opadania od 1.0 do poziomu Sustain |
| **S** | Sustain | 0.0–1.0 (poziom, nie czas!) | głośność utrzymywana, dopóki nuta jest trzymana |
| **R** | Release | sekundy | czas zaniku do 0 po `note_off` (puszczenie nuty) |

Uwaga: **Sustain to poziom**, a nie czas. Czas trwania fazy Sustain zależy od tego, jak długo nuta jest trzymana (długość nuty na piano rollu / przytrzymanie klawisza).

### 5.2. Maszyna stanów w kodzie

`Envelope` przechodzi przez stany: `Idle → Attack → Decay → Sustain → Release → Idle`.

- `note_on()` — start od Attack, poziom = 0.
- `note_off()` — z dowolnej fazy (oprócz Idle) przejście do Release; zanikanie od bieżącego poziomu.
- W każdej próbce `next_level(sample_rate)` przesuwa poziom o `dt = 1/sample_rate`.

Przykład Attack: jeśli `attack = 0.01` s, poziom rośnie o `dt/0.01` na próbkę, aż osiągnie 1.0.

### 5.3. Jak ADSR łączy się z długością nuty

Przy odtwarzaniu sekwencji:

1. W momencie `start` nuty → `NoteOn` → głos startuje (Attack…).
2. Głos trzyma Sustain przez czas odpowiadający `duration`.
3. W momencie `end` → `NoteOff` → Release (dźwięk jeszcze chwilę wybrzmiewa po końcu prostokąta na piano rollu).

Dlatego krótka nuta z długim Release „wycieka” poza wizualny koniec bloku.

### 5.4. Mixer w GUI

Panel Mixer (suwaki A / D / S / R / Vol) edytuje parametry **aktywnej ścieżki**:

- A, D, R: 0–3 s (w UI),
- S i Vol (gain): 0–1.

Obok jest uproszczony wykres kształtu ADSR.

---

## 6. Presety instrumentów — jak są skonstruowane

### 6.1. Struktura presetu (`Instrument`)

Preset to zestaw parametrów, **nie** nagrany sample:

```text
Instrument {
  name      — nazwa wyświetlana (Piano / Bass / Synth)
  waveform  — kształt fali oscylatora
  adsr      — Attack, Decay, Sustain, Release
  gain      — bazowa głośność (0–1)
}
```

Trzy fabryki w `instrument.cpp`:

### 6.2. Piano

| Parametr | Wartość | Po co |
|----------|---------|--------|
| Waveform | Sine | miękkie, „czytelne” brzmienie |
| Attack | 0,005 s | prawie natychmiastowy atak (jak uderzenie młoteczka) |
| Decay | 0,25 s | szybkie opadanie po ataku |
| Sustain | 0,2 | niski poziom trzymania (fortepian naturalnie cichnie) |
| Release | 0,35 s | dłuższe wybrzmiewanie |
| Gain | 0,35 | nieco głośniej niż pozostałe |

### 6.3. Bass

| Parametr | Wartość | Po co |
|----------|---------|--------|
| Waveform | Saw | bogatsze harmoniczne, „grubszy” bas |
| Attack | 0,01 s | krótki atak |
| Decay | 0,15 s | szybkie dojście do sustain |
| Sustain | 0,7 | bas ma być słyszalny przez całą nutę |
| Release | 0,12 s | krótkie cięcie |
| Gain | 0,3 | |

### 6.4. Synth

| Parametr | Wartość | Po co |
|----------|---------|--------|
| Waveform | Square | klasyczne „synthowe”, ostre brzmienie |
| Attack | 0,05 s | zauważalne narastanie (pad / lead) |
| Decay | 0,1 s | |
| Sustain | 0,65 | |
| Release | 0,25 s | |
| Gain | 0,25 | nieco ciszej (square bywa agresywny) |

### 6.5. Ścieżki a presety

Przy starcie aplikacji:

- track 0 ← `piano()`
- track 1 ← `bass()`
- track 2 ← `synth()`

Użytkownik może zmienić ADSR/Volume w Mixerze; kształt fali presetu zostaje (zmiana waveform jest możliwa przez zapis/odczyt projektu JSON, gdzie pole `waveform` jest serializowane).

Funkcja `instruments::render` / `play` składa oscylator + ADSR + gain w bufor PCM (używane m.in. w testach i prostym `AudioEngine`).

---

## 7. Syntezator — czym jest i jak gra wiele nut naraz

### 7.1. Idea

**Syntezator** w NoteCraft to warstwa, która:

1. na żądanie uruchamia i kończy dźwięki (`note_on` / `note_off`),
2. utrzymuje wiele równoległych **głosów** (voices),
3. miesza je do jednego sygnału mono.

To nie jest zewnętrzny VST — własna implementacja w `notecraft.audio` (`Synth`, `Voice`).

### 7.2. Głos (`Voice`)

Jeden głos = jedna aktualnie brzmiąca nuta:

```text
próbka = oscylator.next_sample()
       × envelope.next_level()
       × amplitude
```

gdzie `amplitude = instrument.gain × velocity` (velocity znormalizowane do 0–1).

- `start(...)` — ustawia falę, częstotliwość, ADSR, `note_on` na obwiedni.
- `release()` — `note_off` (faza Release).
- `kill()` — natychmiastowe wyciszenie (Idle).

### 7.3. Polifonia i wybór slotu

`Synth` ma domyślnie **32 głosy**. Gdy wszystkie zajęte, `pick_slot` wybiera kandydata według priorytetu:

1. najpierw wolne (nieaktywne),
2. potem już zwolnione (w Release),
3. w ostateczności najstarszy głos (steal).

Dzięki temu da się grać akordy i nakładające się nuty z trzech ścieżek jednocześnie.

### 7.4. Miks wyjściowy

```text
mix = suma próbek wszystkich głosów
wyjście = tanh(mix × master_gain)
```

`tanh` działa jak miękki limiter — ogranicza przester przy wielu głośnych głosach.

### 7.5. Render do PCM

Każda próbka float [−1, 1] jest skalowana do `int16`: `× 32767`. Sample rate domyślnie **44100 Hz**, mono.

---

## 8. Odtwarzanie (playback)

### 8.1. Sequencer

Z sekwencji nut budowana jest lista zdarzeń:

- w `note.start` → `NoteOn` (id, pitch, velocity, track),
- w `note.end()` → `NoteOff` (id).

Zdarzenia są sortowane po czasie. Przy odtwarzaniu, co próbkę audio, pozycja w tickach rośnie o:

```text
ticks_per_sample = 480 / (czas_beatu_w_sekundach × sample_rate)
```

Gdy pozycja dojdzie do zdarzenia, wywoływane jest `synth.note_on` / `note_off` z ustawieniami instrumentu danej ścieżki (`waveform`, `adsr`, `gain`).

### 8.2. Player

`Player` owija `Sequencer` w strumień SFML (`sf::SoundStream`): w wątku audio renderuje chunki po 512 próbek. GUI woła Play / Pause / Stop, zmienia BPM, podgląda nuty — synchronizacja przez mutex.

Stany: `Stopped`, `Playing`, `Paused`. Pause zwalnia głosy; Stop wraca playhead na 0.

### 8.3. Podgląd z klawiatury komputerowej

Układ FL-style (offsety od bazowego C):

- dolny rząd `Z X C V B N M` (+ czarne `S D G H J`) — oktawa od `typing_base_c` (domyślnie 60 = C4),
- górny rząd `Q W E R T Y U I` (+ cyfry) — oktawa wyżej,
- `-` / `=` (lub numpad) — przesunięcie bazy o oktawę w dół / w górę.

Preview używa osobnych kluczy głosów w syntezatorze, żeby nie kolidować z nutami z sekwencji.

---

## 9. MIDI

Moduł `notecraft.midi`:

- **Export** — sekwencja → Standard MIDI File (`.mid` / `.midi`),
- **Import** — plik MIDI → `Sequence` (nuty trafiają na **aktywną** ścieżkę w GUI).

Czas MIDI jest mapowany na ticki projektu (480 PPQN). Import/eksport dotyczy modelu nut; brzmienie (presety ADSR) to już domena projektu NoteCraft, nie samego pliku MIDI.

---

## 10. Projekt (JSON)

Moduł `notecraft.project` (Boost.JSON) zapisuje:

- wersję formatu,
- BPM / nuty (start, pitch, duration, velocity, track),
- wszystkie 3 instrumenty (waveform, ADSR, gain),
- indeks aktywnej ścieżki.

Domyślna ścieżka pliku: `notecraft_project.json`. Można też uruchomić `NoteCraft.exe sciezka.json` (lub `.mid`).

---

## 11. Podsumowanie łańcucha: od kliknięcia do dźwięku

1. Użytkownik klika w piano roll → powstaje `Note` (ticki + pitch + track).
2. Play → `Sequencer` zamienia nuty na `NoteOn`/`NoteOff` w czasie zależnym od BPM.
3. `NoteOn` → `Synth` zajmuje `Voice`: ustawia częstotliwość z pitchu, falę i ADSR z presetu ścieżki.
4. `Oscillator` generuje falę; `Envelope` moduluje głośność w czasie (ADSR).
5. Głosy są sumowane, ograniczane (`tanh`) i wysyłane do głośników przez SFML.

W skrócie: **piano roll edytuje partyturę**, **presety opisują brzmienie**, **oscylator generuje falę**, **ADSR kształtuje dynamikę**, a **syntezator** łączy to wszystko w polifoniczne odtwarzanie na żywo.
