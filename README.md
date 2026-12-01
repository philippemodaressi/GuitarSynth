# Guitar Synth – gitarr till syntar och pianon

Ett VST3/AU-plugin (plus ett fristående program) som lyssnar på gitarren, känner av vilken ton du spelar och spelar den tonen med ett syntljud eller ett piano. Du kan alltså använda gitarren som klaviatur.

## Ljud

| Syntar (följer bends och vibrato) | Klaviatur (polyfoniska, klingar ut som ett riktigt piano) |
|---|---|
| Saw Lead, Square Lead, Supersaw Pad, Synth Bas, Synth Brass, Orgel | Elpiano (FM), Flygel, Honky-Tonk Piano, Felt Piano |

Pluginet skickar också ut **MIDI** för tonerna du spelar. I en DAW som kan skicka MIDI vidare från en effekt (till exempel Reaper, Bitwig eller Cubase) kan du alltså låta gitarren spela **vilket VST-instrument som helst**, till exempel ett samplat piano. Ableton tar inte emot MIDI från ljudeffekter, så där får du använda de inbyggda ljuden.

## Bra att veta

- **En ton i taget.** Tonföljaren är monofonisk, alltså spelar den bara en ton åt gången. Ackord går inte att följa från en vanlig gitarrsignal. Till det behövs en hexafonisk pickup, till exempel Roland GK.
- **Latens ungefär 20 ms** från anslag till ljud. Det är normalt för guitar-to-synth och ungefär som en Boss SY-1.
- Pianona är syntetiserade, inte samplade. Vill du ha ett riktigt realistiskt flygel kan du använda MIDI-utgången till ett samplat piano.

### Tips för bäst tonföljning
1. Använd **halspickupen** och dra ner tonratten en bit.
2. Lägg pluginet **först** i kedjan, alltså före distortion, delay och chorus.
3. Spela tydligt och dämpa strängar du inte spelar på.
4. Ställ **Tröskel** så att den orange markeringen i nivåmätaren ligger strax över bruset. Mätaren blir turkos när den hör dig.

## Rattar

| Ratt | Vad den gör |
|---|---|
| Tröskel | Hur starkt du måste spela för att syntljudet ska starta. Lägre värde ger känsligare start. |
| Oktav | Flyttar syntens ton −2 till +2 oktaver. Gäller även MIDI-utgången. |
| Glide | Hur mjukt syntarna glider mellan tonerna vid hammer-on och slides. |
| Ljushet | Filteröppning för syntarna och hur hårt hammaren slår för pianona. |
| Release | Hur länge tonen klingar efter att du slutat spela. |
| Dynamik | Hur mycket syntens volym följer gitarrens volym (gäller inte pianona). |
| Ren gitarr | Blandar in den torra gitarrsignalen. |
| Syntvolym | Syntens utnivå. |
| Reverb | Inbyggt rum. |
| Följ bends | Syntarna följer dina bends och ditt vibrato steglöst. |
| Sustainpedal | Pianotonerna klingar ut fritt, som när man trampar på pedalen. |

---

## Så får du fram pluginfilen

### Alternativ A: GitHub bygger åt dig (enklast, du behöver inte installera något)
1. Skapa ett gratiskonto på github.com och ett nytt repository.
2. Ladda upp alla filer i den här mappen. Mappen `.github` måste följa med.
3. Gå till fliken **Actions**. Bygget startar av sig självt och tar ungefär 10–15 minuter.
4. Öppna den färdiga körningen och ladda ner **GuitarSynth-Windows** eller **GuitarSynth-macOS** under *Artifacts*.

### Alternativ B: Bygg själv
**Windows:** Installera [Visual Studio 2022 Community](https://visualstudio.microsoft.com/) med *Desktop development with C++*, [CMake](https://cmake.org/download/) och [Git](https://git-scm.com/). Kör sedan:

```
cmake -B build
cmake --build build --config Release
```

**Mac:** Installera Xcode Command Line Tools (`xcode-select --install`) och CMake (`brew install cmake`). Kör sedan:

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

JUCE-ramverket laddas ner automatiskt första gången. Färdiga filer hamnar i `build/GuitarSynth_artefacts/Release/`.

### Installera
- **Windows:** kopiera `Guitar Synth.vst3` till `C:\Program Files\Common Files\VST3\`
- **Mac:** kopiera `Guitar Synth.vst3` till `~/Library/Audio/Plug-Ins/VST3/` och `Guitar Synth.component` (AU, för Logic och GarageBand) till `~/Library/Audio/Plug-Ins/Components/`

Låt sedan DAW:en söka efter nya plugins. Lägg **Guitar Synth** som effekt på gitarrspåret och slå på monitorering eller inspelning.

**Utan DAW:** I mappen *Standalone* finns ett vanligt program. Välj ditt ljudkort under *Options → Audio settings* och spela direkt.

## Projektstruktur
```
Source/DSP/PitchTracker.h   tonföljare (YIN-algoritm + anslagsdetektering)
Source/DSP/SynthEngine.h    alla ljud (syntar, orgel, FM-elpiano, modala pianon)
Source/DSP/GuitarSynth.h    kopplar ihop allt
Source/Plugin*.cpp/h        JUCE-plugin + gränssnitt
tests/offline_render.cpp    test: simulerad gitarr -> kontrollerar toner och renderar WAV-filer
```

Testet kan köras utan JUCE: `g++ -O2 -std=c++17 -ISource tests/offline_render.cpp -o test && ./test`

Licens: JUCE 8 används under AGPLv3, eller under JUCE:s egen licens om du vill sälja pluginet.
