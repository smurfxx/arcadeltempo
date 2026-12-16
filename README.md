# arcadeltempo — Ark of Time (1997) on today's systems

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

**[Italiano](#italiano)** · **[English](#english)**

Porting amatoriale e non ufficiale di **Ark of Time**, l'avventura grafica sviluppata in Italia da Trecision
(1997): il gioco originale, dalla propria copia del CD, su Windows, Linux e Steam Deck.

An unofficial fan port of **Ark of Time**, the graphic adventure made in Italy by Trecision (1997): the
original game, from your own copy of the CD, on Windows, Linux and Steam Deck.

> **Nessun file del gioco è incluso, e non lo sarà mai.** Serve una copia originale del CD.
> **No game files are included, nor ever will be.** You need an original copy of the CD.

---

## Italiano

- [Che cos'è](#che-cosè)
- [Che cosa serve](#che-cosa-serve)
- [1. Preparare i file del gioco](#1-preparare-i-file-del-gioco)
- [2. Installazione](#2-installazione): [Windows](#windows) · [Linux](#linux) · [Steam Deck](#steam-deck)
- [Comandi](#comandi)
- [Salvataggi, impostazioni e lingua](#salvataggi-impostazioni-e-lingua)
- [Problemi frequenti](#problemi-frequenti)
- [Compilare dal codice sorgente](#compilare-dal-codice-sorgente)
- [Strumenti per chi studia il gioco](#strumenti-per-chi-studia-il-gioco)
- [Licenza e note legali](#licenza-e-note-legali)

### Che cos'è

`aotplay` esegue il gioco originale: legge `AOT.EX_` dalla tua copia del CD e ne esegue il codice su un
interprete x86, mentre DOS, DOS/4GW, grafica VESA, audio Miles, mouse e tastiera sono ricostruiti per i
sistemi di oggi con SDL2. Il gioco è quindi quello del 1997, con in più:

- finestra o schermo intero a qualsiasi risoluzione;
- salvataggi istantanei in qualsiasi momento (9 slot con anteprima), anche durante filmati e dialoghi;
- un menu di pausa con comandi, opzioni e volume;
- testi in italiano, inglese, francese, tedesco, spagnolo o giapponese, e sottotitoli dei filmati;
- supporto ai controller (Steam Deck, Xbox, PlayStation…).

È un progetto amatoriale, gratuito e non ufficiale, non affiliato né approvato dai titolari dei diritti del
gioco.

### Che cosa serve

- Il **CD originale della versione DOS** di Ark of Time, **completo**, oppure una sua immagine (ISO, NRG,
  BIN/CUE…) fatta dal tuo CD. Vedi sotto quale versione serve.
- Windows 10 o 11 (64 bit), oppure Linux a 64 bit, oppure una Steam Deck.
- Circa 520 MB di spazio per i file del CD.

#### Quale versione del gioco serve

arcadeltempo funziona con la **versione DOS completa** del CD, quella che si installava e si giocava da
MS-DOS: è stato provato con `AOT.EX_` **versione 1.00M**. Il player esegue il codice del gioco e ne sostituisce
alcune funzioni a indirizzi precisi, quindi altre versioni dell'eseguibile potrebbero non funzionare.

- **Serve il CD intero, così com'è**: circa 79 file e 513 MB, con `AOT.EX_`, gli archivi `AOT*.TAF`,
  `AOTS.TAF`, `SMP.TAF`, il parlato `DIALOGUE.DAT` e `SENTENCE.DAT` (circa 240 MB insieme) e i filmati `.AN` con il loro audio `.PCM`.
- **Le versioni "rippate" o ridotte non sono supportate**: quelle distribuite senza filmati o senza parlato,
  ricompresse o con file rinominati non funzionano, o si interrompono durante il gioco.
- Per controllare la versione: all'avvio le prime righe di `aotplay.log` (vedi [Salvataggi](#salvataggi-impostazioni-e-lingua))
  dice `ARK OF TIME - Version 1.00M`.

### 1. Preparare i file del gioco

Il programma ha bisogno di **tutti i file del CD** in una cartella (`AOT.EX_`, `AOTS.TAF`, `AOT0.TAF`…
`DIALOGUE.DAT`, i file `.AN` e `.PCM`). Maiuscole e minuscole nei nomi non contano.

- **Dal CD**: inserisci il CD e copia tutto il suo contenuto nella cartella `gioco` del programma (vedi sotto).
- **Da un'immagine ISO**: su Windows doppio clic sul file (viene aperta come un'unità), poi copia tutto;
  su Linux apri l'immagine dal file manager, oppure `sudo mount -o loop,ro immagine.iso /mnt`.
- **Da qualsiasi immagine (ISO, NRG di Nero, BIN/CUE, MDF/MDS, IMG)**: usa `cdimage.py`, incluso nei
  pacchetti e in questo repository. Serve Python 3 (già presente su Linux e Steam Deck; su Windows si
  installa da [python.org](https://www.python.org/downloads/)):

  ```
  python3 cdimage.py Ark_of_time.nrg gioco
  ```

  (su Windows: `py cdimage.py Ark_of_time.nrg gioco`). Con `--list` mostra solo l'elenco dei file.
  L'immagine viene solo letta. Con BIN/CUE va indicato il file `.bin`.

### 2. Installazione

Le versioni pronte si scaricano dalla pagina **[Releases](https://github.com/smurfxx/arcadeltempo/releases)**:
`ArkOfTime-windows-x86_64.zip` per Windows, `ArkOfTime-linux-x86_64.tar.gz` per Linux e Steam Deck.

Con [RecompLauncher](https://recomplauncher.com) basta scegliere l'immagine del CD (ISO, BIN/CUE, NRG, MDF, IMG) o
la cartella con i suoi file: il launcher installa il gioco, ne copia i file e lo avvia, con lingua, sottotitoli,
schermo intero e volume nella pagina del gioco. I salvataggi stanno allora nella cartella del gioco (`recompdata`).

#### Windows

1. Scompatta `ArkOfTime-windows-x86_64.zip`, per esempio in `Documenti\ArkOfTime`.
2. Copia i file del CD nella cartella `ArkOfTime\gioco`.
3. Doppio clic su `aotplay.exe`.

Windows potrebbe mostrare "Windows ha protetto il PC" perché il programma non è firmato: scegli
*Ulteriori informazioni* → *Esegui comunque*. Per un collegamento con opzioni (per esempio la lingua):
tasto destro su `aotplay.exe` → *Crea collegamento*, poi nelle proprietà aggiungi le opzioni in fondo a
*Destinazione*, per esempio `...\aotplay.exe --lang I`.

#### Linux

1. Scompatta il pacchetto: `tar xzf ArkOfTime-linux-x86_64.tar.gz -C ~/Giochi`
2. Copia i file del CD in `~/Giochi/ArkOfTime/gioco`.
3. Avvia `~/Giochi/ArkOfTime/ArkOfTime.sh` (doppio clic dal file manager, oppure dal terminale).

Il pacchetto funziona sulle distribuzioni degli ultimi anni (glibc 2.29 o successiva) e include SDL2.
Si può aggiungere a Steam come gioco non di Steam, come sulla Steam Deck.

#### Steam Deck

1. Passa alla **modalità Desktop** (tasto Steam → Accensione → Passa al desktop).
2. Con il browser scarica `ArkOfTime-linux-x86_64.tar.gz` dalla pagina Releases. Nel file manager (Dolphin)
   tasto destro sul file → *Estrai* → *Estrai qui*, poi sposta la cartella `ArkOfTime` dove preferisci,
   per esempio in `/home/deck/Games`.
3. Copia i file del CD nella cartella `ArkOfTime/gioco`: da una chiavetta USB o una scheda SD, oppure da
   un'immagine con Konsole:

   ```
   cd ~/Games/ArkOfTime
   python3 cdimage.py ~/Downloads/Ark_of_time.nrg gioco
   ```

4. Apri Steam (sempre in modalità Desktop) → *Aggiungi un gioco* → *Aggiungi un gioco non di Steam* →
   *Sfoglia*, scegli `ArkOfTime.sh` (se non compare, imposta il filtro su *Tutti i file*) →
   *Aggiungi i programmi selezionati*.
5. Torna alla **modalità Gioco** e avvia "ArkOfTime.sh" dalla libreria (nella sezione *Non di Steam*).
   Nelle proprietà del gioco puoi cambiare il nome in "Ark of Time" e aggiungere le opzioni di avvio, per
   esempio `--lang I`.

Il gioco parte a tutto schermo. Se i pulsanti non rispondono, nelle impostazioni del controller del gioco
scegli il layout **Gamepad**. Il trackpad destro (come mouse) e il touch screen funzionano comunque.

### Comandi

| Tastiera e mouse | Controller | Azione |
|---|---|---|
| Mouse | Levette (croce: piano; LT tenuto: ancora più piano) | Muove il puntatore |
| Clic sinistro | A | Cammina, scegli |
| Clic destro | B | Interagisci, parla |
| Esc | View / Back | Salta il filmato; nel gioco chiede se uscire |
| Y / N | Y / X | Sì / no alla domanda di uscita |
| F1 | LB | Sottotitoli durante i filmati |
| F12 | Menu / Start | Menu: salvataggi, comandi, opzioni, esci (il gioco resta in pausa) |
| Ctrl+S / Ctrl+L | RB (salva) | Salva / carica nello slot rapido |
| Ctrl+1…9 | — | Sceglie lo slot rapido |
| F11 o Alt+Invio | — | Finestra o schermo intero |

Nel menu: mouse, oppure frecce/croce per spostarsi, Invio/A per scegliere, Esc/B per tornare al gioco.
Il filmato iniziale dura circa 6 minuti; il puntatore compare dopo il primo dialogo.

### Salvataggi, impostazioni e lingua

I salvataggi istantanei (`stati/slot1.aots`… con l'anteprima), le impostazioni (`aotplay.cfg`, `AOT.INI`)
e il registro (`aotplay.log`) stanno in:

| Sistema | Cartella |
|---|---|
| Windows | `%APPDATA%\arcadeltempo\ArkOfTime` |
| Linux e Steam Deck | `~/.local/share/arcadeltempo/ArkOfTime` |

La cartella del gioco viene solo letta. Le versioni precedenti usavano `.../Trecision/ArkOfTime`: al primo
avvio i salvataggi vengono spostati da soli. Uno stato si ricarica solo con lo stesso `AOT.EX_`.

La **lingua dei testi** è quella del sistema, se il gioco la ha; si sceglie con `--lang`. Il parlato è
quello del CD. Quando i testi non sono in inglese i sottotitoli dei filmati partono accesi.

Opzioni (`aotplay [CARTELLA_DEL_GIOCO] [opzioni]`):

| Opzione | Effetto |
|---|---|
| `--lang I` | testi in italiano (`E` inglese, `F` francese, `G` tedesco, `S` spagnolo, `J` giapponese) |
| `--subtitles on` / `off` | sottotitoli dei filmati accesi o spenti all'avvio |
| `--fullscreen` | a tutto schermo |
| `--scale N` | finestra N volte 640×480 |
| `--nosound` | senza audio |
| `--save CARTELLA` | salvataggi e impostazioni in un'altra cartella |

Senza `CARTELLA_DEL_GIOCO` il gioco viene cercato nella cartella corrente e nelle cartelle `gioco` o `game`
accanto al programma.

### Problemi frequenti

- **"File di Ark of Time non trovati"**: nella cartella `gioco` devono esserci direttamente `AOT.EX_` e
  gli altri file, non una sottocartella con il CD dentro.
- **Il gioco non parte o si chiude**: guarda `aotplay.log` nella cartella dei salvataggi; per segnalare il
  problema apri una [issue](https://github.com/smurfxx/arcadeltempo/issues) e allega quel file.
- **Linux: "version GLIBC_2.xx not found"**: la distribuzione è troppo vecchia; compila dal sorgente.
- **Nessun suono su Linux**: serve PulseAudio, PipeWire o ALSA funzionanti; `--nosound` per provare senza.
- **Steam Deck: i pulsanti non fanno niente**: layout del controller *Gamepad* (vedi sopra).
- **Il gioco si interrompe in un punto preciso, per esempio all'inizio di un filmato o di un dialogo**: di
  solito manca un file. Controlla di avere il CD completo (vedi [Quale versione del gioco serve](#quale-versione-del-gioco-serve)),
  non una versione "rippata".
- **Uno stato non si carica**: è stato salvato con un altro `AOT.EX_` (un'altra edizione del CD) o con
  una diversa scelta dell'audio (`--nosound`).

### Compilare dal codice sorgente

Serve un compilatore C++17, CMake 3.16 o successivo e SDL2.

**Linux** (Debian/Ubuntu; su altre distribuzioni i pacchetti hanno nomi simili):

```
sudo apt install build-essential cmake libsdl2-dev git
git clone https://github.com/smurfxx/arcadeltempo.git
cd arcadeltempo
cmake -S engine -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/aotplay ~/Giochi/ArkOfTime/gioco
```

**Windows**: installa [MSYS2](https://www.msys2.org/), apri *MSYS2 MINGW64* ed esegui:

```
pacman -S git mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-SDL2 zip
git clone https://github.com/smurfxx/arcadeltempo.git
cd arcadeltempo
sh engine/package/package-windows.sh
```

Il pacchetto pronto è in `dist/ArkOfTime-windows-x86_64.zip`.

**Pacchetti**: `sh engine/package/package-linux.sh --runtime` crea il pacchetto Linux/Steam Deck dentro il
Steam Runtime (serve Docker o Podman). Il workflow di GitHub crea entrambi i pacchetti a ogni modifica, e
con un tag (`git tag v0.1 && git push origin v0.1`) li pubblica come Release.

### Strumenti per chi studia il gioco

- `engine/` contiene anche `aot`, un visualizzatore delle stanze, e `aotvm`, il banco di prova
  dell'interprete. Documentazione tecnica (in italiano): [engine/README.md](engine/README.md).
- `extract.py` estrae immagini, suoni, testi, filmati e modelli 3D dai file del CD, per uso personale
  (Python 3.10+ con `numpy` e `Pillow`): `python3 extract.py CARTELLA_DEL_GIOCO CARTELLA_DI_USCITA`.
  Il materiale estratto è protetto da copyright: non ridistribuirlo.
- I formati dei file e le note sul reverse engineering sono in [FORMATS.md](FORMATS.md) (in italiano).

### Licenza e note legali

Il codice di arcadeltempo è software libero, distribuito con licenza
[GNU GPL versione 3](LICENSE): puoi usarlo, studiarlo, modificarlo e ridistribuirlo alle condizioni della
licenza. Il programma è fornito così com'è, senza alcuna garanzia.

*Ark of Time* e tutti i suoi contenuti (codice, grafica, musica, voci, testi) appartengono ai rispettivi
titolari dei diritti. Questo repository non contiene alcun file o contenuto del gioco, e chi lo usa deve
possedere una copia originale. Non condividere i file del CD né il materiale estratto. Nomi e marchi sono
citati solo per indicare con quale gioco il programma è compatibile.

---

## English

- [What it is](#what-it-is)
- [What you need](#what-you-need)
- [1. Getting the game files ready](#1-getting-the-game-files-ready)
- [2. Installation](#2-installation): [Windows](#windows-1) · [Linux](#linux-1) · [Steam Deck](#steam-deck-1)
- [Controls](#controls)
- [Saves, settings and language](#saves-settings-and-language)
- [Troubleshooting](#troubleshooting)
- [Building from source](#building-from-source)
- [Tools for studying the game](#tools-for-studying-the-game)
- [Licence and legal notes](#licence-and-legal-notes)

### What it is

`aotplay` runs the original game: it reads `AOT.EX_` from your copy of the CD and runs its code on an x86
interpreter, while DOS, DOS/4GW, VESA graphics, Miles audio, mouse and keyboard are rebuilt for today's
systems with SDL2. So the game is the 1997 one, plus:

- window or full screen at any resolution;
- save states at any moment (9 slots with pictures), even during movies and dialogues;
- a pause menu with controls, options and volume;
- texts in Italian, English, French, German, Spanish or Japanese, and movie subtitles;
- controller support (Steam Deck, Xbox, PlayStation…).

It is a free, unofficial fan project, not affiliated with or endorsed by the rights holders of the game.

### What you need

- The **original CD of the DOS version** of Ark of Time, **complete**, or an image of it (ISO, NRG,
  BIN/CUE…) made from your CD. See below which version is needed.
- Windows 10 or 11 (64-bit), or 64-bit Linux, or a Steam Deck.
- About 520 MB of space for the CD files.

#### Which version of the game is needed

arcadeltempo works with the **complete DOS version** of the CD, the one that was installed and played from
MS-DOS: it has been tested with `AOT.EX_` **version 1.00M**. The player runs the game's code and replaces some
of its functions at precise addresses, so other versions of the executable may not work.

- **The whole CD is needed, as it is**: about 79 files and 513 MB, with `AOT.EX_`, the `AOT*.TAF`,
  `AOTS.TAF` and `SMP.TAF` archives, the speech `DIALOGUE.DAT` and `SENTENCE.DAT` (about 240 MB together) and the `.AN` movies with their
  `.PCM` sound.
- **"Ripped" or cut-down versions are not supported**: those passed around without movies or speech,
  recompressed or with renamed files do not work, or stop during the game.
- To check the version: at the start the first lines of `aotplay.log` (see [Saves](#saves-settings-and-language))
  says `ARK OF TIME - Version 1.00M`.

### 1. Getting the game files ready

The program needs **all the files of the CD** in one folder (`AOT.EX_`, `AOTS.TAF`, `AOT0.TAF`…
`DIALOGUE.DAT`, the `.AN` and `.PCM` files). Upper and lower case in the names do not matter.

- **From the CD**: insert it and copy all its contents into the program's `game` folder (see below).
  The packages come with an empty folder called `gioco` ("game" in Italian): either name works.
- **From an ISO image**: on Windows double-click it (it opens as a drive), then copy everything; on Linux
  open it from the file manager, or `sudo mount -o loop,ro image.iso /mnt`.
- **From any image (ISO, Nero NRG, BIN/CUE, MDF/MDS, IMG)**: use `cdimage.py`, included in the packages
  and in this repository. It needs Python 3 (already there on Linux and Steam Deck; on Windows install it
  from [python.org](https://www.python.org/downloads/)):

  ```
  python3 cdimage.py Ark_of_time.nrg game
  ```

  (on Windows: `py cdimage.py Ark_of_time.nrg game`). `--list` only lists the files. The image is only
  read. For BIN/CUE give the `.bin` file.

### 2. Installation

Ready-made versions are on the **[Releases](https://github.com/smurfxx/arcadeltempo/releases)** page:
`ArkOfTime-windows-x86_64.zip` for Windows, `ArkOfTime-linux-x86_64.tar.gz` for Linux and Steam Deck.

With [RecompLauncher](https://recomplauncher.com) you only pick the CD image (ISO, BIN/CUE, NRG, MDF, IMG) or the
folder with its files: the launcher installs the game, copies its files and starts it, with language, subtitles,
full screen and volume on the game's page. Saves are then kept in the game's folder (`recompdata`).

#### Windows

1. Unpack `ArkOfTime-windows-x86_64.zip`, for example into `Documents\ArkOfTime`.
2. Copy the CD files into `ArkOfTime\gioco` (or a new folder `ArkOfTime\game`).
3. Double-click `aotplay.exe`.

Windows may say "Windows protected your PC" because the program is not signed: choose *More info* →
*Run anyway*. For a shortcut with options (the language, for example): right-click `aotplay.exe` →
*Create shortcut*, then in its properties add the options at the end of *Target*, for example
`...\aotplay.exe --lang E`.

#### Linux

1. Unpack the package: `tar xzf ArkOfTime-linux-x86_64.tar.gz -C ~/Games`
2. Copy the CD files into `~/Games/ArkOfTime/gioco` (or `~/Games/ArkOfTime/game`).
3. Run `~/Games/ArkOfTime/ArkOfTime.sh` (double-click it in the file manager, or from a terminal).

The package works on the distributions of recent years (glibc 2.29 or later) and includes SDL2. It can be
added to Steam as a non-Steam game, as on the Steam Deck.

#### Steam Deck

1. Switch to **Desktop Mode** (Steam button → Power → Switch to Desktop).
2. With the browser, download `ArkOfTime-linux-x86_64.tar.gz` from the Releases page. In the file manager
   (Dolphin) right-click it → *Extract* → *Extract archive here*, then move the `ArkOfTime` folder where you
   like, for example to `/home/deck/Games`.
3. Copy the CD files into `ArkOfTime/gioco`: from a USB stick or SD card, or from an image with Konsole:

   ```
   cd ~/Games/ArkOfTime
   python3 cdimage.py ~/Downloads/Ark_of_time.nrg gioco
   ```

4. Open Steam (still in Desktop Mode) → *Add a Game* → *Add a Non-Steam Game* → *Browse*, pick
   `ArkOfTime.sh` (if it is not listed, set the filter to *All files*) → *Add Selected Programs*.
5. Go back to **Gaming Mode** and start "ArkOfTime.sh" from the library (under *Non-Steam*). In the game's
   properties you can rename it to "Ark of Time" and add launch options, for example `--lang E`.

The game starts in full screen. If the buttons do nothing, pick the **Gamepad** layout in the game's
controller settings. The right trackpad (as a mouse) and the touch screen work in any case.

### Controls

| Keyboard and mouse | Controller | Action |
|---|---|---|
| Mouse | Sticks (d-pad: slow; LT held: slower) | Move the pointer |
| Left click | A | Walk, choose |
| Right click | B | Interact, talk |
| Esc | View / Back | Skip the movie; in the game asks to quit |
| Y / N | Y / X | Yes / no to the quit question |
| F1 | LB | Subtitles during the movies |
| F12 | Menu / Start | Menu: saves, controls, options, quit (the game stays paused) |
| Ctrl+S / Ctrl+L | RB (save) | Save / load the quick slot |
| Ctrl+1…9 | — | Choose the quick slot |
| F11 or Alt+Enter | — | Window or full screen |

In the menu: the mouse, or arrows/d-pad to move, Enter/A to choose, Esc/B to go back to the game.
The opening movie lasts about 6 minutes; the pointer appears after the first dialogue.

### Saves, settings and language

Save states (`stati/slot1.aots`… with their pictures), settings (`aotplay.cfg`, `AOT.INI`) and the log
(`aotplay.log`) are in:

| System | Folder |
|---|---|
| Windows | `%APPDATA%\arcadeltempo\ArkOfTime` |
| Linux and Steam Deck | `~/.local/share/arcadeltempo/ArkOfTime` |

The game folder is only read. Earlier versions used `.../Trecision/ArkOfTime`: on the first start the saves
are moved by themselves. A state loads only with the same `AOT.EX_`.

The **language of the texts** is the system's, if the game has it; `--lang` picks another one. The speech
is the one on the CD. When the texts are not in English, movie subtitles start on.

Options (`aotplay [GAME_FOLDER] [options]`):

| Option | Effect |
|---|---|
| `--lang E` | texts in English (`I` Italian, `F` French, `G` German, `S` Spanish, `J` Japanese) |
| `--subtitles on` / `off` | movie subtitles on or off at the start |
| `--fullscreen` | full screen |
| `--scale N` | window N times 640×480 |
| `--nosound` | no sound |
| `--save FOLDER` | saves and settings in another folder |

Without `GAME_FOLDER` the game is looked for in the current folder and in the folders `gioco` or `game`
next to the program.

### Troubleshooting

- **"Ark of Time game files not found"**: `AOT.EX_` and the other files must be right inside the `gioco`
  (or `game`) folder, not in a subfolder with the CD inside.
- **The game does not start or closes**: look at `aotplay.log` in the save folder; to report the problem
  open an [issue](https://github.com/smurfxx/arcadeltempo/issues) and attach that file.
- **Linux: "version GLIBC_2.xx not found"**: the distribution is too old; build from source.
- **No sound on Linux**: PulseAudio, PipeWire or ALSA must work; `--nosound` to try without.
- **Steam Deck: the buttons do nothing**: *Gamepad* controller layout (see above).
- **The game stops at a precise point, for example at the start of a movie or a dialogue**: usually a file is
  missing. Check that you have the complete CD (see [Which version of the game is needed](#which-version-of-the-game-is-needed)),
  not a "ripped" version.
- **A state does not load**: it was saved with another `AOT.EX_` (another edition of the CD) or with a
  different sound choice (`--nosound`).

### Building from source

You need a C++17 compiler, CMake 3.16 or later and SDL2.

**Linux** (Debian/Ubuntu; other distributions have similar package names):

```
sudo apt install build-essential cmake libsdl2-dev git
git clone https://github.com/smurfxx/arcadeltempo.git
cd arcadeltempo
cmake -S engine -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/aotplay ~/Games/ArkOfTime/gioco
```

**Windows**: install [MSYS2](https://www.msys2.org/), open *MSYS2 MINGW64* and run:

```
pacman -S git mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-SDL2 zip
git clone https://github.com/smurfxx/arcadeltempo.git
cd arcadeltempo
sh engine/package/package-windows.sh
```

The finished package is `dist/ArkOfTime-windows-x86_64.zip`.

**Packages**: `sh engine/package/package-linux.sh --runtime` builds the Linux/Steam Deck package inside the
Steam Runtime (Docker or Podman needed). The GitHub workflow builds both packages on every change and, for a
tag (`git tag v0.1 && git push origin v0.1`), publishes them as a release.

### Tools for studying the game

- `engine/` also has `aot`, a room viewer, and `aotvm`, the interpreter's test bench. Technical
  documentation (in Italian): [engine/README.md](engine/README.md).
- `extract.py` extracts pictures, sounds, texts, movies and 3D models from the CD files, for personal use
  (Python 3.10+ with `numpy` and `Pillow`): `python3 extract.py GAME_FOLDER OUTPUT_FOLDER`.
  The extracted material is copyrighted: do not redistribute it.
- File formats and reverse-engineering notes are in [FORMATS.md](FORMATS.md) (in Italian).

### Licence and legal notes

The code of arcadeltempo is free software, released under the [GNU GPL version 3](LICENSE): you may use,
study, change and redistribute it under the terms of the licence. The program comes as it is, without any
warranty.

*Ark of Time* and all its contents (code, graphics, music, voices, texts) belong to their respective rights
holders. This repository contains no file or content of the game, and whoever uses it must own an original
copy. Do not share the CD files or the extracted material. Names and trademarks are mentioned only to say
which game the program works with.
