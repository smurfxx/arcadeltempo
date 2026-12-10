# Motore (C++17 + SDL2)

Nuovo motore portabile che legge i file originali di Ark of Time. Per ora è un **visualizzatore di stanze**:
sfondo, oggetti, animazioni, Simon in 3D con le texture e la camera della stanza, pannelli di
pavimento e ostacoli. La logica di gioco (script, inventario, dialoghi) non c'è ancora.

## Compilazione

Serve un compilatore C++17, CMake ≥ 3.16 e SDL2.

**Windows (MinGW)**: scarica `SDL2-devel-2.32.x-mingw.zip` dalle release di SDL e scompattalo, poi:

```
cmake -S engine -B build -G Ninja -DCMAKE_PREFIX_PATH=<SDL2>/x86_64-w64-mingw32
cmake --build build
```

`SDL2.dll` viene copiata accanto a `aot.exe`.

**Debian/Ubuntu**:

```
sudo apt install build-essential cmake libsdl2-dev
cmake -S engine -B build && cmake --build build
```

Android è previsto: i file vengono letti con `SDL_RWops`, che su Android funziona anche con gli asset.

## Uso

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
| `src/vm/memory.h` | memoria piatta a 32 bit (32 MB), la prima pagina non è mappata per intercettare i puntatori nulli |
| `src/vm/le.*` | caricatore LE: oggetti agli indirizzi originali (`0x10000` codice, `0x70000` dati) e rilocazioni |
| `src/vm/cpu.*` | interprete 386 + x87, convenzione di chiamata Watcom (`eax`, `edx`, `ebx`, `ecx`), hook, `int` e porte I/O |
| `tools/aotvm.cpp` | banco di prova |

Prove (`aotvm`):

- `aotvm CARTELLA unpack`: esegue il decompressore originale su tutte le voci compresse di `AOT0.TAF` e lo confronta
  con quello in C++. Risultato: 19 su 19 identiche, circa 50 milioni di istruzioni al secondo.
- `aotvm CARTELLA init`: carica `DATA` agli indirizzi originali ed esegue il reset "nuova partita" (`0x4A7F2`).
  Con `AOTVM_ZERO=1` le tabelle vengono prima azzerate: la funzione riscrive 1835 byte, uguali a quelli di `DATA`.

## Da fare / da verificare

- VM: avviare `main` (`0x31BD4`) con le funzioni di file, memoria, video, mouse, timer e suono sostituite da codice
  nativo;
- posizione verticale della stanza sullo schermo 640×480 (ora in alto) e interfaccia sotto;
- velocità reale delle animazioni (ora 12 fps) e quali oggetti sono visibili all'inizio;
- illuminazione con le luci della stanza (ora una luce fissa);
- Simon non viene ancora nascosto dagli oggetti in primo piano;
- distinzione pavimento/ostacolo dei pannelli (ora: altezza < 50 = pavimento, ipotesi);
- tutta la logica di gioco oltre a quanto sopra.
