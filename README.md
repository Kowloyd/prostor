# PROSTOR? – reverb + delay pedala by fiftyONE³ (VST3 / AU / Standalone)

Emulacija u duhu Red Panda **Context** pedale: 8 reverb algoritama, paralelni stereo delay, dinamika (duck/expand), dvije vrste beskonačnog sustain-a i MIDI learn.

## Kontrole

| Kontrola | Funkcija |
|---|---|
| **BLEND** | odnos dry/wet (do 100% wet) |
| **PRE** | pre-delay 0–500 ms |
| **DECAY** | dužina repa (zavisi od moda; u GATED = dužina gate-a, u REVERSE = dužina segmenta) |
| **HI** | visoke frekvencije u repu (u smjeru kazaljke = svjetlije) |
| **LO** | niske frekvencije u repu (u smjeru kazaljke = punije) |
| **MOD** | modulacija – karakter zavisi od moda (vidi dolje) |
| **SHIFT: BAL** | balans reverb ↔ delay (lijevo = samo reverb, sredina = oba, desno = samo delay) |
| **SHIFT: DELAY / FDBK** | vrijeme delay-a 10 ms – 2 s / feedback |
| **SHIFT: RATE** | brzina modulacije (u SPRING = brzina tremola, u GRAIN = brzina „pomjeranja” rezonanci) |
| **SHIFT: THRESH / RECOV** | prag i vrijeme oporavka za dinamiku |
| **DYNAMICS** | DUCK (reverb se povlači dok sviraš) / OFF / EXP (reverb raste na jače note) |
| **TRAILS** | kad je ON, rep se nastavlja i nakon bypass-a |
| **INF TYPE** | FREEZE (zamrzava rep, novi signal ne ulazi) / SUST (rep je beskonačan, a novi signal se slaže preko njega) |
| **ON/OFF** prekidač | bypass (crveni LED = efekat uključen) |
| **INFINITE** prekidač | kratak klik = uključi/isključi, držanje = aktivno samo dok držiš |
| **MODE** | klikni na naziv moda ili okreni birač |
| **< >** / klik na naziv | 12 fabričkih preseta |

### Modovi
- **ROOM**: brza gradnja, rane refleksije, zgušnjava zvuk. MOD = blagi chorus.
- **HALL**: sporija gradnja i duži početni delay. MOD = nasumična modulacija koja ne mijenja visinu tona.
- **CATHEDRAL**: ogroman reflektivni prostor (do 25 s). MOD = duboka modulacija.
- **GATED**: gust reverb koji se naglo zatvara (nelinearni decay). DECAY = trajanje gate-a.
- **REVERSE**: obrnuti „swell” koji raste i postaje svjetliji. MOD = dodaje normalni reverb.
- **PLATE**: svijetao i gust studijski plate.
- **SPRING**: disperzivna opruga sa karakterističnim „drip” zvukom. MOD = dubina tremola, RATE = brzina tremola.
- **GRAIN**: granularni reverb. Nizak MOD daje sablasne, polako pomjerajuće rezonance, a visok MOD daje oblak raštimovanih fragmenata (povremeno i oktavu gore).

## MIDI learn
1. **Desni klik** na bilo koji potenciometar, prekidač ili footswitch, pa izaberi **MIDI Learn** (kontrola dobija narandžasti prsten koji pulsira).
2. Pomjeri kontroler na svom MIDI uređaju i dodjela je gotova. Mapirane kontrole imaju narandžastu tačkicu.
3. Desni klik → **Clear MIDI assignment** briše jednu dodjelu, a **Clear all** sve.

- Za footswitch-eve (ON/OFF, INFINITE, TRAILS) CC ≥ 64 = uključeno, < 64 = isključeno. Ekspresiona pedala ili sustain pedala rade direktno.
- **Program Change** 0–11 bira fabrički preset.
- MIDI mapiranja se čuvaju zajedno sa projektom u DAW-u.
- MIDI LED treperi na svaku primljenu poruku.

> U DAW-u pošalji MIDI na PROSTOR track: u Abletonu „MIDI To → PROSTOR”, u Reaperu MIDI send/receive na track sa pluginom.

## Kompajliranje

Potrebno: **CMake 3.22+** i kompajler (Windows: Visual Studio 2022 sa „Desktop development with C++”, macOS: Xcode). JUCE 8 se preuzima automatski.

**Windows**
```
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```
Plugin: `build\Prostor_artefacts\Release\VST3\PROSTOR.vst3` → kopiraj u `C:\Program Files\Common Files\VST3\`

**macOS**
```
cmake -B build -G Xcode
cmake --build build --config Release
```
VST3 → `~/Library/Audio/Plug-Ins/VST3/`, AU (`.component`) → `~/Library/Audio/Plug-Ins/Components/`

Uz plugin se gradi i **Standalone** aplikacija (radi bez DAW-a).

**Linux**: potrebni su paketi `libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig1-dev`, a zatim iste dvije `cmake` komande.

## Logo
Logo se nalazi u `Resources/logo.png` i ugrađuje se automatski. Ako ga zamijeniš drugim PNG fajlom (najbolje kvadratnim), poslije ponovnog kompajliranja pojavljuje se na pedali.

## Font
Za natpise se koristi **Montserrat** (ExtraBold za naslove, Medium za ostalo). Fajlovi su `Resources/font_bold.ttf` i `Resources/font.ttf`, pod slobodnom OFL licencom (`Resources/Montserrat-OFL.txt`). Font se mijenja tako što zamijeniš te fajlove i ponovo kompajliraš.

## Struktura
```
Source/dsp/ProstorEngine.h   – sav DSP (čisti C++, bez JUCE-a)
Source/PluginProcessor.*     – parametri, preseti, čuvanje stanja
Source/MidiLearn.h           – MIDI learn (lock-free, thread-safe)
Source/PluginEditor.*        – GUI pedale
tests/engine_test.cpp        – test stabilnosti DSP-a:  g++ -std=c++17 -O2 tests/engine_test.cpp && ./a.out
tests/host_test.cpp          – test plugina (cmake -DPROSTOR_BUILD_TESTS=ON)
```

*PROSTOR je nezavisna emulacija i nije povezana sa firmom Red Panda.*
