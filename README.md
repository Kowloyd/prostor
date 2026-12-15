# PROSTOR? — Reverb + Delay
### by fifty**ONE**³ · VST3 / AU / Standalone · Windows, macOS (Apple Silicon + Intel), Linux

![PROSTOR?](docs/screenshot.png)

Reverb i delay u duhu boutique pedala poput Red Panda Context: osam algoritama prostora, paralelni stereo
delay, dinamika (duck / expand) i beskonačni sustain. Iz iste porodice kao CHESTITKA!: iste kontrole, fontovi
i raspored, ali svoja boja (kašmir-siva ploča, crna slova, terakota akcenti). Zvuk, kod i dizajn su naši.

---

## Novo u v1.1

- **GUI 1100 × 760** u stilu porodice (CHESTITKA!): naslov Montserrat ExtraBold, hardverski displej za presete,
  crni knobovi sa skalom, metalni prekidači i footswitch-evi, terakota linije između sekcija, crni logo dolje.
- **MONO / STEREO** metalni prekidač (pravi DSP, iste jačine, bez klikova pri prebacivanju).
- **LO CUT / HI CUT** na wet signalu (12 dB/okt, glatke promjene).
- **SYNC** (FREE / SYNC): delay prati tempo DAW-a, 14 notnih vrijednosti (triole i punktirane), do 4 s.
- **RANDOM**: novi zvuk u muzički upotrebljivim granicama, bez diranja sigurnosnih i sistemskih podešavanja.
- **MIDI LEARN dugme**, MIDI IN / OUT lampice, MIDI SETUP meni, učenje CC-a i nota.
- **Preseti**: 20 fabričkih + USER banka: SAVE, SAVE AS, RENAME, overwrite, DELETE, oznaka EDITED.
- **Zoom 50–150 %** (dugme SIZE ili povlačenje ugla), pamti se.
- **Logic Pro**: glavni AU je sad pravi *Audio FX* (ranije je bio registrovan kao MIDI efekat, pa ga Logic
  ne bi ponudio u običnom slotu) + posebna **PROSTOR? MIDI** verzija za ugrađeni MIDI u Logic-u.
- **Ispravljeno**: tekst koji je iskakao iznad knobova pri prelasku mišem (oblačić vrijednosti Slider-a,
  uključen „na hover"). Nema više pop-up oblačića ni tooltip-ova; ime i vrijednost stoje fiksno ispod knoba.
- **Ispravljeno**: zaštita izlaza: INFINITE SUSTAIN + jak feedback mogli su da naraste iznad 0 dBFS.
  Sada beskonačni rep polako tone kad se prepuni, a wet signal ima limiter na −1 dBFS.
- **Ispravljeno**: klik ako se mod promijeni usred bypass prelaza; bool parametri se uvijek tačno vraćaju iz
  projekta; Universal Binary podešavanje je sad prije `project()` (inače ga CMake ignoriše).

---

## Kontrole

| Sekcija | Kontrola | Šta radi |
|---|---|---|
| **MODE** | 8 modova | Room · Hall · Cathedral · Gated · Reverse · Plate · Spring · Grain |
| **REVERB** | BLEND | Dry / wet, equal-power (0 % = ulaz netaknut, bit-identičan). |
| | PRE-DELAY | 0–500 ms prije repa. |
| | DECAY | Dužina repa (GATED: trajanje gate-a, REVERSE: dužina segmenta). |
| | MONO / STEREO | MONO: (L+R)/2 na oba kanala, iste jačine kao STEREO. |
| **DAMPING** | HI / LO | Koliko visokih / niskih ostaje u repu (u smjeru kazaljke = više). |
| **MODULATION** | MOD / RATE | Zavisi od moda: chorus repa, tremolo opruge, granularni oblak, dodatni reverb uz REVERSE. |
| **DELAY** | BALANCE | Reverb ↔ delay (sredina = oba). |
| | TIME | 10 ms – 2 s; uz SYNC notna vrijednost (1/32 … 1/1, T = triola, . = punktirana), prikazuje i ms. |
| | FEEDBACK | Ponavljanja. |
| | FREE / SYNC | Slobodno vrijeme ili tempo DAW-a (prati promjene tempa, radi i kad je transport zaustavljen). |
| **FILTER** | LO CUT / HI CUT | High-pass 20 Hz (OFF) – 1 kHz / low-pass 1 kHz – 20 kHz (OFF) na wet signalu. |
| **DYNAMICS** | DUCK / OFF / EXPAND, THRESHOLD, RECOVERY | Rep se povlači dok sviraš (DUCK) ili raste sa dinamikom (EXPAND). |
| dolje | INFINITE | Kratak klik = uključi / isključi, držanje = radi dok držiš. FREEZE / SUSTAIN bira vrstu. |
| | ON | Bypass; CUT / TRAILS bira da li rep zvoni i poslije isključivanja. DAW-ov bypass je isti parametar. |
| gore | RANDOM · BANK · < > · SAVE · SAVE AS | Preseti (klik na displej: meni sa Rename, Delete, folder). |
| | MIDI LEARN · MIDI SETUP · SIZE | MIDI i veličina prozora. |

Dupli klik na knob vraća podrazumijevanu vrijednost. Desni klik na bilo koju kontrolu: MIDI Learn / Forget MIDI / Reset.

---

## Preseti

- **SAVE**: user preset se prepisuje; fabrički se snima kao novi u USER banku.
- **SAVE AS**: novo ime (ako postoji, pita za prepisivanje). **Rename / Delete**: klik na displej.
- Displej pokazuje **EDITED** kad promijeniš preset i **SAVED** kad snimiš.
- User preseti: `Documents/fiftyONE3/PROSTOR/Presets/*.prostor` (lako ih je kopirati i dijeliti).
- Preset čuva zvuk (svi knobovi, mod, dinamika, filteri, sync i notna vrijednost, INF TYPE);
  ON, INFINITE, TRAILS i MONO/STEREO su podešavanja nastupa i rutiranja, čuvaju se u projektu, ne u presetu.
- Fabrički preseti su i u DAW-ovoj listi programa; MIDI Program Change 0–19 bira fabričke, 20+ user.

---

## MIDI

**MIDI LEARN:** klikni dugme MIDI LEARN, klikni kontrolu, pa pomjeri knob ili pritisni dugme na kontroleru.
Kontrola koja čeka MIDI pulsira terakota okvirom; dodijeljene imaju malu tačku. Ili: desni klik → MIDI Learn.
- CC pomjera knobove i prekidače; MIDI nota uključuje / isključuje footswitch-eve i prekidače.
- Jedna poruka kontroliše jednu kontrolu (ponovni learn je premješta). Dodjele se čuvaju u projektu i kao
  podrazumijevane za nove instance.

**MIDI SETUP:** MIDI Thru, slanje CC-a kad se naučena kontrola pomjeri (LED prstenovi / motorizovani faderi),
Program Change → preset, slanje Program Change-a pri promjeni preseta, kanal, lista dodjela, brisanje.
**IN / OUT** lampice trepere uz poruke. DAW-ova automatizacija i mapiranje rade uvijek, nezavisno od MIDI LEARN.

| DAW | Kako MIDI stiže do PROSTOR? |
|---|---|
| **Logic Pro** | **PROSTOR?** (Audio FX) + Logic-ov *Learn Assignment*, ili **PROSTOR? MIDI** na instrument kanalu sa gitarom u *Side Chain* meniju (vidi `INSTALL.md`). |
| **Ableton Live** | MIDI kanal, *MIDI To* → gitarski kanal → *PROSTOR?* (VST3). |
| **Cubase / Nuendo** | MIDI kanal, *Output* → *PROSTOR?* (VST3). |
| **Reaper** | MIDI ulaz na kanalu sa pluginom ili MIDI send ka njemu. |
| **Bitwig, Studio One, FL Studio** | Usmjeri MIDI kanal ili kontroler na plugin. |
| **Samostalna aplikacija** | *Options → Audio/MIDI Settings* → MIDI ulaz i izlaz. |

---

## Kvalitet i validacija

Lokalno (Linux build); CI ponavlja isto na Windows-u i Mac-u pri svakom push-u:

- **pluginval, nivo 10 (najstroži): SUCCESS** (VST3): otvaranje, editor, obrada, stanje, automatizacija,
  thread safety, sabirnice, fuzz parametara.
- **auval** (Apple-ov test, isti koji radi Logic) u CI-ju za obje AU verzije.
- **115 provjera plugina**, sve prolaze, između ostalog:
  - **svih 23 parametra** stvarno mijenjaju zvuk (nijedan nije „odspojen"), imaju ispravan default, tekst i
    automatizaciju; projekat ih vraća tačno; projekti iz v1.0 se otvaraju;
  - svih 20 fabričkih preseta: čisto učitavanje, ispod klipovanja (vrh 0,79); Save / Save As / Rename /
    overwrite / Delete; preseti preživljavaju nove sesije; promjena preseta svakih 0,5 s dok svira je stabilna;
  - RANDOM: 40 nasumičnih zvukova, svi čujni, ispod klipovanja, zaštićena podešavanja netaknuta;
  - MIDI learn (CC i note), kanal, MIDI OUT bez eha, Thru, Program Change in / out;
  - SYNC tačan do milisekunde (1/4, 1/8, 1/8., 1/4T, 1/2, 1/1 @ 60 BPM = 4 s), prati promjenu tempa,
    radi i sa zaustavljenim transportom;
  - LO / HI CUT: 100 Hz / 8 kHz prigušeni 40 / 38 dB; pomjeranje tokom sviranja bez klikova; dry netaknut;
  - MONO: L = R; jačina kao STEREO na svih 8 modova (±0,03 dB wet); mono-in / stereo-out, mono / mono,
    stereo / stereo; prebacivanje bez klikova; side-chain ulaz MIDI verzije;
  - BLEND 0 i bypass: ulaz bit-identičan, latencija 0; bypass, INFINITE i MODE tokom sviranja bez klikova;
  - **44,1 / 48 / 88,2 / 96 / 192 kHz × bafer 32–4096** (i nasumične veličine): bez NaN-a, klikova i skokova
    nivoa; najviše ~20 % jednog jezgra (192 kHz, bafer 32); **0 alokacija memorije u audio callback-u**;
  - **10 minuta sviranja uz nasumičnu automatizaciju svake 2 s**: stabilno, vrh 1,04, bez rasta nivoa;
  - **GUI**: na 50 / 75 / 100 / 125 / 150 % svaka kontrola dobija prelaz mišem, klik, povlačenje i puštanje
    (110 interakcija): klik pogađa pravu kontrolu, povlačenje mijenja vrijednost, nikad se ne pojavi
    oblačić, tooltip ili tekst.
- **AddressSanitizer + UBSan**: DSP i plugin testovi bez grešaka memorije i nedefinisanog ponašanja.
- **DSP testovi** (engine): svih 8 modova na 44,1 / 48 / 96 kHz, ekstremna podešavanja, oba INFINITE tipa,
  promjena moda, dinamika, mono / stereo, filteri, opseg delay-a.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DPROSTOR_PLUGIN_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release                                  # DSP engine
build/ProstorPluginTest_artefacts/Release/ProstorPluginTest        # plugin (PROSTOR_QUICK=1 preskače 10-min test)
build/ProstorSnapshot_artefacts/Release/ProstorSnapshot /tmp       # snimci GUI-ja na 50–150 %
```

---

## Build

Potrebno: CMake ≥ 3.22, Git i kompajler (Windows: Visual Studio 2022 ili noviji · macOS: Xcode · Linux:
build-essential + `libasound2-dev libjack-jackd2-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev
libxinerama-dev libxrandr-dev libxrender-dev libfreetype6-dev libfontconfig1-dev libgl1-mesa-dev`).

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
JUCE 8 se preuzme automatski (ili `-DJUCE_DIR=/putanja/do/JUCE`). Na Mac-u je build automatski Universal
(arm64 + x86_64). Rezultati: `build/Prostor_artefacts/Release/` (VST3, AU, Standalone) i na Mac-u
`build/ProstorMidi_artefacts/Release/AU/PROSTOR MIDI.component`.

**GitHub:** svaki push pokreće `.github/workflows/build.yml`: build za Windows, macOS (dvije grupe mašina) i
Linux, testovi, pluginval, auval i paketi pod *Actions → Artifacts* (uključujući **PROSTOR-Setup-Windows.exe**).
Za stranicu *Releases*: *Actions → release → Run workflow*. Instalacija: `INSTALL.md`.

---

## Struktura

```
Source/dsp/ProstorEngine.h   DSP (C++ bez JUCE-a): 8 algoritama, delay, dinamika, infinite, mono/stereo, zaštita izlaza
Source/dsp/WetFilters.h      LO CUT / HI CUT (TPT SVF)
Source/PluginProcessor.*     parametri, sync, MIDI, RANDOM, stanje, globalna podešavanja
Source/MidiControl.h         MIDI learn tabela i opcije (lock-free)
Source/Presets.*             20 fabričkih preseta i USER banka
Source/PluginEditor.*        GUI 1100 × 760 (zoom 50–150 %)
Source/ProstorLookAndFeel.*  knobovi, fontovi, boje
tests/engine_test.cpp        DSP testovi
tests/plugin_test.cpp        testovi plugina
tests/snapshot.cpp           snimci GUI-ja (razvoj)
packaging/windows/           Inno Setup instalacija
Resources/                   fontovi Inter i Montserrat (SIL OFL 1.1), logo.png
```

## Licence
- **JUCE 8**: AGPLv3 ili komercijalna licenca (besplatni „Starter" plan do 50.000 $ prihoda godišnje).
  Za prodaju ili dijeljenje sa zatvorenim kodom treba JUCE licenca.
- **Inter** i **Montserrat**: SIL Open Font License 1.1 (`Resources/*-LICENSE.txt`).
- fiftyONE³ logo pripada vlasniku. „Red Panda" i „Context" su zaštitni znaci svojih vlasnika; PROSTOR? nije povezan sa njima.
