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

## Da fare / da verificare

- posizione verticale della stanza sullo schermo 640×480 (ora in alto) e interfaccia sotto;
- velocità reale delle animazioni (ora 12 fps) e quali oggetti sono visibili all'inizio;
- illuminazione con le luci della stanza (ora una luce fissa);
- Simon non viene ancora nascosto dagli oggetti in primo piano;
- distinzione pavimento/ostacolo dei pannelli (ora: altezza < 50 = pavimento, ipotesi);
- tutta la logica di gioco.
