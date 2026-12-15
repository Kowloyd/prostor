# PROSTOR? — instalacija

U paketu su:
- **PROSTOR.vst3**: plugin za DAW (Ableton, Cubase, Reaper, FL Studio, Studio One, Bitwig...), prima i šalje MIDI
- **PROSTOR.component** (samo Mac): Audio Unit, običan Audio FX za Logic Pro / GarageBand
- **PROSTOR MIDI.component** (samo Mac): isti PROSTOR? kao Logic-ov „MIDI-controlled effect", za MIDI LEARN
  i Program Change u Logic-u (vidi dolje)
- **PROSTOR.app / PROSTOR.exe / PROSTOR**: samostalna aplikacija, radi bez DAW-a
- **PROSTOR-Setup-Windows.exe** (Windows): instalacija jednim klikom

U DAW-u traži **PROSTOR?** (proizvođač „Prostor Audio"), kategorija Reverb.

---

## Windows (10 i 11, 64-bit)

**Najlakše:** pokreni **PROSTOR-Setup-Windows.exe** → Next → Install. VST3 ide u
`C:\Program Files\Common Files\VST3\`, a samostalna aplikacija u Start meni.
Ako Windows prikaže „Windows protected your PC": *More info → Run anyway* (plugin nije potpisan plaćenim sertifikatom).

Ručno: kopiraj folder **PROSTOR.vst3** u `C:\Program Files\Common Files\VST3\`.

Zatim u DAW-u pokreni rescan pluginova:
- Ableton: *Options → Preferences → Plug-ins → Rescan*
- Reaper: *Options → Preferences → VST → Re-scan*
- FL Studio: *Options → Manage plugins → Find plugins*
- Cubase: *Studio → VST Plug-in Manager → Rescan*

---

## macOS (Apple Silicon M1–M5 i Intel)

1. Dupli klik na ZIP da se raspakuje.
2. Finder → **Go → Go to Folder...** (⇧⌘G) → upiši `~/Library/Audio/Plug-Ins/` i Enter.
3. Kopiraj:
   - **PROSTOR.vst3** u folder `VST3`
   - **PROSTOR.component** i **PROSTOR MIDI.component** u folder `Components`

   Ako neki folder ne postoji, napravi ga.
4. Otvori **Terminal** (Applications → Utilities), nalijepi i pritisni Enter:
   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/PROSTOR.vst3 ~/Library/Audio/Plug-Ins/Components/PROSTOR.component ~/Library/Audio/Plug-Ins/Components/"PROSTOR MIDI.component"
   ```
   Bez ovoga macOS blokira plugin, jer nije notarizovan kod Apple-a.
5. **Logic Pro**: *Logic Pro → Settings → Plug-in Manager*, označi PROSTOR? i klikni *Reset & Rescan Selection*.
   Ostali DAW-ovi: pokreni rescan pluginova.

### Logic Pro: koju verziju koristiti
- **PROSTOR?** (Audio FX): ubaci ga na gitarski kanal u bilo koji Audio FX slot (mono ili stereo kanal).
  Sve radi: preseti, MONO/STEREO, SYNC sa tempom projekta, automatizacija. Za MIDI kontroler koristi
  Logic-ov *Learn Assignment* (Control Surfaces → Learn).
- **PROSTOR? MIDI**: kad želiš ugrađeni MIDI LEARN, Program Change ili MIDI OUT:
  1. Napravi novi **Software Instrument** kanal.
  2. U **Instrument** slot izaberi *AU MIDI-controlled Effects → Prostor Audio → PROSTOR? MIDI*.
  3. U prozoru plugina, gore desno, u meniju **Side Chain** izaberi gitarski kanal (ili ulaz audio kartice).
  4. MIDI kontroler šalji na taj instrument kanal.

  Gitarski kanal tada utišaj ili mu isključi izlaz, da ne čuješ gitaru dva puta.

### Samostalna aplikacija (Mac)
Prevuci **PROSTOR.app** u Applications, pa u Terminalu: `xattr -dr com.apple.quarantine /Applications/PROSTOR.app`

---

## Linux (x86_64)

Kopiraj **PROSTOR.vst3** u `~/.vst3/` (napravi folder ako ne postoji). Radi u Reaperu, Bitwigu, Ardouru, Carla...
Samostalna aplikacija: `./PROSTOR` (ALSA ili JACK).

---

## Samostalna aplikacija (sve platforme)
*Options → Audio/MIDI Settings*: izaberi zvučnu karticu, ulaz (gitara) i izlaz, pa MIDI ulaz i izlaz ako ih koristiš.

## Gdje su moji preseti?
`Documents/fiftyONE3/PROSTOR/Presets/` (fajlovi `.prostor`). Kopiraj ih na drugi računar u isti folder.
