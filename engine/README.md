# Motore (C++17 + SDL2)

Nuovo motore portabile che legge i file originali di Ark of Time. Per ora è un **visualizzatore di stanze**:
sfondo, oggetti, animazioni, Simon in 3D con le texture e la camera della stanza, pannelli di
pavimento e ostacoli. La logica di gioco (script, inventario, dialoghi) non c'è ancora.

## Compilazione

Istruzioni per gli utenti, in italiano e in inglese: [README](../README.md). Qui i dettagli per lo sviluppo.

Serve un compilatore C++17, CMake ≥ 3.16 e SDL2.

**Linux** (Debian/Ubuntu: `sudo apt install build-essential cmake libsdl2-dev`):

```
cmake -S engine -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/aotplay ~/giochi/ArkOfTime
```

**Windows**: MSYS2, shell *MINGW64*, con `mingw-w64-x86_64-{gcc,cmake,ninja,SDL2}`:

```
cmake -S engine -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Con MinGW gli eseguibili sono statici (dipendono solo da `SDL2.dll`); `aotplay.exe` è un programma grafico
(`WIN32_EXECUTABLE`), senza console: i messaggi vanno in `aotplay.log` nella cartella dei salvataggi.
Con le SDL ufficiali (`SDL2-devel-2.32.x-mingw.zip`) basta aggiungere `-DCMAKE_PREFIX_PATH=<SDL2>/x86_64-w64-mingw32`.

Servono i file del CD originale in una cartella: copiati, il CD montato o estratti da un'immagine con
`cdimage.py` (ISO, NRG, BIN/CUE, MDF; nomi Joliet). Maiuscole e minuscole nei nomi non contano (`aot.ex_` va
bene come `AOT.EX_`). Senza cartella sulla riga di comando `aotplay` cerca il gioco nella cartella corrente e
in `gioco` o `game` accanto all'eseguibile (`SDL_GetBasePath`); se non c'è lo dice in una finestra
(`SDL_ShowSimpleMessageBox`), perché chi lo apre con un doppio clic non vede il terminale.

I salvataggi, `AOT.INI` e `aotplay.cfg` vanno in `SDL_GetPrefPath("arcadeltempo", "ArkOfTime")`:
`~/.local/share/arcadeltempo/ArkOfTime/` su Linux, `%APPDATA%\arcadeltempo\ArkOfTime` su Windows. Nelle versioni
precedenti la cartella era `.../Trecision/ArkOfTime`: se la nuova è vuota, il contenuto della vecchia viene spostato.
La lingua dei testi viene dalle impostazioni locali (`LANG=it_IT.UTF-8` → italiano), oppure `--lang I`. Per una
prova senza finestra:
`SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build/aotplay ~/giochi/ArkOfTime --seconds 60 --screenshot prova.bmp`.
Con SDL più vecchie della 2.0.20 il CMake crea da sé il target `SDL2::SDL2`.

**Pacchetti** (`engine/package/`, con `LICENSE.txt`, `LEGGIMI.txt`, `README.txt`, `cdimage.py` e una cartella
`gioco` vuota):

- `package-linux.sh` crea `dist/ArkOfTime-linux-x86_64.tar.gz` con `aotplay` (libstdc++ statica,
  `-DAOT_PORTABLE=ON`, RUNPATH `$ORIGIN/lib`) e il launcher `ArkOfTime.sh` da aggiungere a Steam come gioco non
  di Steam. Con `--runtime` compila dentro l'SDK del Steam Runtime 3 "sniper" (Docker o Podman): glibc 2.29 e la
  SDL2 del runtime inclusa, che è sdl2-compat e quindi porta con sé anche `libSDL3.so.0` (il launcher mette
  `lib/` in `LD_LIBRARY_PATH`, perché SDL3 viene caricata con `dlopen`). Il launcher cerca i file del CD in
  `ArkOfTime/gioco`, `ArkOfTime/game`, `~/Games/ArkOfTime`, `$AOT_GAME_DIR` o su un CD/scheda SD montati, e
  scrive il registro in `~/.local/share/arcadeltempo/ArkOfTime/aotplay.log`.
- `package-windows.sh` (MSYS2 MINGW64) crea `dist/ArkOfTime-windows-x86_64.zip` con `aotplay.exe`, `SDL2.dll` e
  le altre DLL di MSYS2 che servono.
- Il workflow `.github/workflows/build.yml` fa entrambi a ogni push (Linux nel container del runtime, Windows su
  `windows-latest` con MSYS2) e li allega alla run; con un tag `v*` li pubblica come Release.

Sulla Deck (`SteamDeck=1`, o nella modalità Gioco di Steam) il gioco parte sempre a tutto schermo; quando
l'immagine non è un multiplo intero (640×480 su 1280×800) viene scalata in modo morbido.

Android è previsto: i file vengono letti con `SDL_RWops`, che su Android funziona anche con gli asset.

## Uso

### Il gioco originale (`aotplay`)

```
aotplay [CARTELLA_DEL_GIOCO] [--save CARTELLA] [--scale N] [--fullscreen] [--lang E|I|F|G|S|J] [--subtitles on|off]
        [--nosound] [--seconds S --screenshot FILE.bmp]
aotplay --prepare --game=COPIA --out CARTELLA
```

Avvia `AOT.EX_` della copia del gioco nell'interprete x86, con DOS, DOS/4GW, BIOS, VESA, mouse, tastiera, timer
e audio Miles emulati in C++ (vedi sotto). Si gioca con mouse e tastiera come in DOS; Esc chiede se uscire.
I file che il gioco crea (salvataggi, `AOT.INI`) vanno nella cartella delle preferenze dell'utente
(`%APPDATA%\arcadeltempo\ArkOfTime` su Windows) o in quella indicata con `--save`: la cartella del gioco viene solo letta.
`--seconds` esegue S secondi di gioco senza finestra e salva l'ultima schermata (per i test).

`--prepare` è il passo di preparazione per i launcher (RecompLauncher: vedi `recomplauncher.json` nella radice del
repository), in `src/prepare.cpp`: senza finestra e senza chiedere niente copia in CARTELLA i file del CD, da
un'immagine (ISO, BIN o il suo CUE, NRG, MDF, IMG: la stessa lettura di `cdimage.py`) o da una cartella, e stampa
righe `progress 0.40 Testo`. Una copia che non è Ark of Time finisce con `wrong-input game <motivo>`. Il file
`arcadeltempo-copy.txt` in CARTELLA, scritto per ultimo, dice da quale copia viene: se è già quella (o se `--game`
manca e la copia c'è) stampa `progress 1 Already built` e non fa niente. Con `RECOMPLAUNCHER_DATA` impostata e
senza `--save`, salvataggi e impostazioni vanno in quella cartella; con `RECOMPLAUNCHER_MODE=bigpicture` il gioco
parte a tutto schermo (senza salvarlo nelle impostazioni).
Confronto con l'originale in DOSBox 0.74-3 (installato da `INSTALL.EXE`, Sound Blaster 16): stesso filmato,
sottotitoli spenti con l'audio e accesi da F1, stesso dialogo iniziale con Kendal dopo Esc; il puntatore si usa solo
alla fine di quel dialogo (circa 2 minuti), poi i nomi degli oggetti compaiono al passaggio. L'installatore scrive
`AOT.INI` = `01 00 01 00 01 00 64 00 64 00 00 00` + lettera del CD + lingua, come l'host.
**Overlay nel gioco** (`src/ui/`): disegnato dentro l'immagine del gioco alla risoluzione dello schermo, non in
finestre di sistema. Al primo avvio una scheda mostra le avvertenze (porting amatoriale non ufficiale, serve il gioco
originale) e i comandi, con "Non mostrare più all'avvio" (file `avvertenze-lette` nella cartella dei salvataggi).
F12 apre il menu di pausa: Riprendi, Salva partita e Carica partita (9 slot con anteprima, data e ora; uno slot pieno
si sovrascrive con un secondo clic), Comandi, Opzioni (schermo intero, volume, scheda iniziale), Informazioni, Esci.
Il gioco resta fermo finché il menu è aperto; si usa con il mouse, con frecce, Invio ed Esc o con un controller.

**Controller** (`src/pad.h`, SDL GameController: Steam Deck, Xbox, PlayStation…): le levette muovono il puntatore
del gioco (zona morta radiale e curva quadratica), la croce lo muove piano, LT tenuto premuto lo rallenta; A e B sono
clic sinistro e destro, View/Back è Esc, Y e X sono i tasti Y e N (domanda di uscita), LB è F1 (sottotitoli), RB il
salvataggio rapido, Start/Menu apre il menu del player. Nel menu: croce o levetta sinistra per spostarsi, A sceglie,
B chiude. Con un controller collegato la scheda iniziale e la pagina Comandi mostrano i suoi tasti. Mouse, trackpad e
touch screen continuano a funzionare insieme al controller. I messaggi brevi
("Slot 2 salvato") compaiono in basso. Le lettere vengono da un font TrueType già presente nel sistema (Segoe UI su
Windows, DejaVu/Noto/Liberation su Linux, Roboto su Android), rasterizzato dai contorni da `ui/font.cpp`: nessun font
nel repository, nessuna libreria in più; senza font si usano maiuscole 5×7 interne. Volume e schermo intero restano
in `<cartella dei salvataggi>/aotplay.cfg`. L'overlay e i suoi messaggi sono in italiano quando i testi del gioco sono in italiano
(cioè con il sistema in italiano, o `--lang I`), altrimenti in inglese.

**Salvataggi istantanei**: dal menu, oppure al volo con Ctrl+1…9 (slot rapido), Ctrl+S salva, Ctrl+L carica, in
qualsiasi momento (anche durante filmati e dialoghi). Lo stato è l'intera macchina emulata: CPU, 64 MB di memoria
(salvate solo le pagine non vuote, circa 8 MB per slot), file aperti con la loro posizione, timer, mouse, video e audio
Miles; i file sono in `<cartella dei salvataggi>/stati/slotN.aots`, con l'anteprima `slotN.bmp` (160×120). Uno stato
si carica solo con lo stesso `AOT.EX_` e la stessa scelta di audio (`--nosound`); se il file è danneggiato la partita
in corso resta com'era. F2, F3, F5, F6, F8 e F10 li usa il gioco, quindi i comandi del player stanno su Ctrl e F11/F12.
Prova: `AOTVM_SAVE="20:s.aots"` e poi `AOTVM_LOAD=s.aots` con `aotvm boot` danno a 30 s lo stesso schermo e lo
stesso audio, campione per campione, della partita continua.

La finestra parte alla misura più grande (multipli di 640×480) che entra nello schermo; F11 o Alt+Invio passano a
tutto schermo e ritorno. Il filmato iniziale dura circa 6 minuti, non ha puntatore e si salta con Esc.
Lingua dei testi: quella del sistema (italiano su un Windows italiano), oppure `--lang`; il parlato resta quello del
CD (inglese in questa copia). Il gioco mostra i sottotitoli dei filmati solo senza audio (F1 li accende e spegne):
quando i testi non sono in inglese partono accesi (`--subtitles` per scegliere). Audio: musica dei filmati, suoni d'ambiente, effetti e parlato, mixati a 22 050 Hz stereo; `--nosound` lo disattiva.

### Il visualizzatore (`aot`)

```
aot [CARTELLA_DEL_GIOCO] [STANZA] [--panels] [--screenshot FILE.bmp]
```

Senza cartella usa `.` se contiene `AOTS.TAF`, altrimenti `..`. Stanza iniziale predefinita: `11A`.
`--screenshot` disegna un fotogramma, lo salva e chiude il programma (per i test).

| Tasto | Azione |
|---|---|
| PagSu / PagGiù | stanza precedente / successiva |
| Frecce | scorrimento delle stanze larghe 1280 |
| Clic sinistro | mette Simon nel punto del pavimento cliccato |
| Q / E, rotella | ruota Simon |
| + / − | posa precedente / successiva |
| Spazio | riproduce le pose |
| T | fotogramma del viso (labiale) |
| S | mostra / nasconde Simon |
| O | oggetti: nessuno / mascherati / tutti |
| A | animazioni sì / no |
| P | pannelli: verde pavimento, rosso ostacoli |
| Esc | esci |

## Struttura

| File | Contenuto |
|---|---|
| `src/archive.*` | archivi TAF, ricerca delle risorse, parti `NOME1`, `NOME2`… |
| `src/unpack.*` | decompressore FA57F00D |
| `src/gamedata.*` | database `DATAx`: stanze, oggetti, animazioni |
| `src/sprite.*` | sprite RGB555 interi e mascherati |
| `src/room.*` | caricamento di una stanza |
| `src/model3d.*` | modelli `HOMMO`/`PALOMB`, UV, dati 3D delle stanze |
| `src/render.*` | renderer software RGB555 con z-buffer, proiezione, scelta del punto sul pavimento |
| `src/main.cpp` | finestra SDL2 e visualizzatore |

## Logica di gioco: VM x86

La logica originale è codice C compilato dentro `AOT.EXE` (vedi `FORMATS.md`). Il motore la esegue con un piccolo
interprete x86 (`src/vm/`), leggendo `AOT.EX_` dalla copia del gioco dell'utente: nel repository non c'è codice
del gioco. Le funzioni del motore originale chiamate dalla logica vengono intercettate (`Cpu::hook`) e
implementate in C++.

| File | Contenuto |
|---|---|
| `src/vm/memory.h` | memoria piatta a 32 bit (64 MB); gli accessi sotto `0x400` (vettori di interrupt) sono errori |
| `src/vm/le.*` | caricatore LE: gli oggetti vanno a 16 MB (`0x01010000` codice, `0x01070000` dati) per lasciare libero il primo MB |
| `src/vm/cpu.*` | interprete 386 + x87, selettori di segmento, chiamate e salti lontani, interrupt, hook, porte I/O |
| `src/vm/dos.*` | servizi nativi: DOS (`int 21h`), DPMI di DOS/4GW (`int 31h`), VESA/VGA (`int 10h`, DAC), mouse (`int 33h`), BIOS, PIT e IRQ |
| `src/vm/miles.*` | l'API Miles Sound System 3.50F usata dal gioco (`AIL_*`, 33 funzioni) sostituita da codice nativo: campioni, buffer doppi, timer, mixer |
| `src/play.cpp` | `aotplay`: finestra SDL2, tastiera (scancode PC), mouse, tempo reale |
| `tools/aotvm.cpp` | banco di prova |

Memoria del processo emulato: PSP a `0x10000`, ambiente a `0x11000`, uno stub `iret` a `0x12000` (destinazione
predefinita dei vettori), memoria DOS da `0x20000`, finestra video VESA a `0xA0000` (banchi da 64 KB copiati in una
VRAM da 2 MB), heap DPMI da `0x01100000`. Il tempo emulato avanza di 1 ms ogni 20 000 istruzioni (un Pentium veloce);
l'interprete ne esegue circa 75 milioni al secondo, quindi il gioco gira in tempo reale con margine.

Che cosa usa il gioco:

- `AOT.INI` (lo scrive l'installatore): sei `u16` copiati in `+0x20..+0x2A` dei dati (dettaglio, suono, musica,
  due volumi 0–100, ?) e la lettera del CD-ROM. Se manca, l'host ne crea uno con il suono disattivato;
- tastiera: un proprio gestore dell'IRQ 1 (`int 9` → `0x1E620`) che legge la porta `0x60`;
- mouse: un gestore eventi (`int 33h/0Ch` → `0x14EA0`, chiamata lontana con `retf`); l'area impostata con
  `07h/08h` è 8 volte la risoluzione e il gioco divide per 8. Il gestore guarda lo stato dei pulsanti passato a ogni
  chiamata, quindi gli eventi vanno consegnati uno alla volta: un clic rapido è una pressione e poi un rilascio;
- lingua: indice nel 14° byte di `AOT.INI` (1 J, 2 E, 3 S, 4 I, 5 G, 6 F), letto all'avvio;
- sottotitoli dei filmati: il lettore `0x1D2A0` li spegne se c'è l'audio (`[ebp-1Ch]` = byte `+0x232A4`); per
  averli accesi l'host sostituisce in memoria il caricamento di quel byte (`0x1D2BC`, 5 byte) con dei NOP;
- tempo: il contatore 0 del PIT letto con il comando di latch (`0x1F190`) più il contatore BIOS a `0040:006C`;
  con l'audio attivo, invece, i tick di un timer Miles a 200 Hz (callback `0x18D20`, che fa anche le dissolvenze);
- audio: il gioco lo attiva solo se riesce ad aprire `DIG.INI` (l'host ne crea uno). Le funzioni `AIL_*` di Miles
  collegate in `AOT.EXE` sono individuate dalle stringhe di traccia che stampano (`"AIL_start_sample(0x%X)"`) e
  sostituite: niente driver `.DIG`, niente Sound Blaster emulata. Formati usati: 8 bit senza segno, mono, 22 050 Hz;
  i filmati (`INTRO.PCM`…) e il parlato (`DIALOGUE.DAT`) arrivano in streaming a blocchi con
  `AIL_load_sample_buffer`, i suoni delle stanze vengono da `SMP.TAF`;
- video: modo 13h per il logo e il filmato iniziale, poi VESA `110h` (640×480, 15 bit) a banchi.

Prove (`aotvm`):

- `aotvm CARTELLA boot [SECONDI] [CARTELLA_SALVATAGGI]`: avvia il gioco senza finestra. Con `AOTVM_KEYS="2:01,2.1:81"`
  (secondi:scancode), `AOTVM_MOUSE="8:200:330:1"` (secondi:x:y:pulsanti) e `AOTVM_SHOTS="5,9"` simula l'input e salva
  le schermate. Risultato: logo Trecision, filmato iniziale, prima stanza (l'ufficio) con Simon che cammina fino al
  punto cliccato; Esc apre "Are you sure you want to quit (y/n)?".
  Altre variabili: `AOTVM_WAV=file.wav` salva tutto l'audio prodotto, `AOTVM_NOSOUND=1` lo disattiva,
  `AOTVM_WATCH="19FF0,1A040"` conta quante volte vengono eseguiti quegli indirizzi, `AOTVM_LANG=I` sceglie la lingua dei testi, `AOTVM_SUBTITLES=1` accende i sottotitoli dei filmati, `AOTVM_VERBOSE=1` registra file
  aperti, porte e campioni avviati. `aotplay` accetta `AOTPLAY_EVENTS="2:k29,7:m:400:660,8:l:400:660,8.03:L:400:660,9:s,13:q"`
  (secondi:evento, in coordinate della finestra): gli eventi passano da SDL come quelli veri; con
  `SDL_VIDEODRIVER=dummy` gira senza finestra. Altri eventi: `v:N` / `c:N` salva / carica lo slot N, `p` salva
  l'intera finestra (overlay compreso) in `aotplay-win-N.bmp`; `jN` / `JN` premono / rilasciano il pulsante N di un
  controller virtuale SDL (`SDL_GameControllerButton`: 0 A, 1 B, 4 Back, 6 Start, 10 RB, 12 croce giù…) e
  `a:ASSE:VALORE` ne muove le levette, così il controller si prova senza averne uno (con `SteamDeck=1` come sulla Deck). Con una cartella di salvataggi nuova
  parte la scheda iniziale: `1:k28` (Invio) la chiude. Con l'audio: musica del filmato iniziale, ambiente dell'ufficio con dissolvenza
  in entrata, dialogo con Kendal con le battute parlate e il testo che avanza alla fine di ciascuna.

Prove (`aotvm`):

- `aotvm CARTELLA unpack`: esegue il decompressore originale su tutte le voci compresse di `AOT0.TAF` e lo confronta
  con quello in C++. Risultato: 19 su 19 identiche, circa 50 milioni di istruzioni al secondo.
- `aotvm CARTELLA init`: carica `DATA` agli indirizzi originali ed esegue il reset "nuova partita" (`0x4A7F2`).
  Con `AOTVM_ZERO=1` le tabelle vengono prima azzerate: la funzione riscrive 1835 byte, uguali a quelli di `DATA`.

## Da fare / da verificare

- audio: volume e pan degli effetti vanno confrontati con il DOS (il mixer è lineare, senza interpolazione);
- `aotplay` provato su Linux (Debian/Ubuntu); Android (tocco come mouse); prova di una partita intera;
- posizione verticale della stanza sullo schermo 640×480 (ora in alto) e interfaccia sotto;
- velocità reale delle animazioni (ora 12 fps) e quali oggetti sono visibili all'inizio;
- illuminazione con le luci della stanza (ora una luce fissa);
- Simon non viene ancora nascosto dagli oggetti in primo piano;
- distinzione pavimento/ostacolo dei pannelli (ora: altezza < 50 = pavimento, ipotesi);
- tutta la logica di gioco oltre a quanto sopra.
