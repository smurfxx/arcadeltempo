# Ark of Time (1997) — formati dei file

Ricostruiti dall'eseguibile `AOT.EX_` (versione 1.00M). Gli indirizzi sono quelli
dell'oggetto codice LE una volta caricato (base `0x10000`; offset nel file = indirizzo − `0x10000` + `0x2CE00`).
Tutti i valori sono little endian.

| Stato | Formato |
|---|---|
| ✅ completo | TAF, compressione FA57F00D, sfondi, oggetti, effetti sonori, parlato, testi, filmati |
| 🟡 parziale | animazioni delle stanze (5 stanze su 66 non tornano), dialoghi `IDxx` (stringhe sì, struttura no), tabelle di `DATA` diverse da stanze/oggetti/animazioni |
| ❌ da fare | dati 3D (`xx?3D`), modello del protagonista (`HOMMO`, `INST3D`, `TEXTURES`), font, icone, cursore |

## Eseguibile

- `AOT.EX_` = `AOT.EXE`: formato LE con DOS/4GW, compilato con Watcom C/C++32 (1995). Nessun simbolo di debug.
- Audio: Miles Sound System 3.50F (driver `.DIG`). Video: VESA a 16 bit per il gioco, VGA mode 13h per i filmati.
- Oggetto 1 (codice): base `0x10000`, 93 pagine, nel file a `0x2CE00`.
- Oggetto 2 (dati): base `0x70000`, 27 pagine inizializzate, nel file a `0x89E00`; il resto è BSS.

## TAF (archivi)

```
u32 index_size                      ; n * 24
struct { char name[8]; u8 unk[8]; u32 offset; u32 size; } entries[n]
data...                             ; offset relativo alla fine dell'indice
```

Ogni voce è compressa (vedi sotto). Contenuto:

| Archivio | Contenuto |
|---|---|
| `AOT0` | grafica d'interfaccia: `ICONE1/2`, `FRECC` (cursore), font, `INSTBM*` (schermate), `HOMMO`, `INST3D`, `TEXTURES` (modello 3D) |
| `AOT1`…`AOT8` | stanze, raggruppate per capitolo: `xxyRO`, `xxyOB`, `xxyANn` |
| `AOT31`…`AOT34` | dati 3D delle stanze `xxy3Dn` |
| `AOTS` | database `DATAx`, testi `SENTSx`, dialoghi `IDnnx` (x = lingua E F G I J S) |
| `SMP` | effetti e musica: file WAV standard (8 bit mono, 22050 Hz) |

`xxy` è il codice della stanza (es. `11A`). Una risorsa più grande di 600000 byte viene divisa in
parti `NOME`, `NOME1`, `NOME2`… da concatenare in ordine.

## Compressione FA57F00D (`0x1B5B0`)

```
u32 magic = 0xFA57F00D
u32 unpacked_size
... stream
```

Lo stream si consuma da entrambe le estremità: i letterali in avanti dall'inizio, le word di controllo
a 16 bit all'indietro dalla fine.

- Una word di flag contiene 16 flag, letti dal bit più significativo.
- Flag 0: copia 1 byte letterale.
- Flag 1: leggi un'altra word `w` dalla fine; `distanza = w >> 4`, `lunghezza = 18 − (w & 0xF)` (3…18).
  La copia è byte per byte, quindi le sovrapposizioni sono ammesse.
- Ci si ferma quando i due puntatori si incontrano. Il padding a 4 byte produce 1–3 byte in eccesso, da scartare.
- Se il compresso non è più piccolo di `unpacked_size`, i dati sono memorizzati in chiaro.

## Grafica

Pixel a 16 bit **RGB555** (`0RRRRRGGGGGBBBBB`).

- `xxyRO` (sfondo): 640×300, oppure 1280×300 per le stanze panoramiche a scorrimento (`1AA`, `24A`, `86A`), oppure 640×480 (`21A`).
- `INSTBM1`: schermata 640×480. Le altre `INSTBM*` hanno un'intestazione ancora da capire.

### Oggetti delle stanze (`xxyOB`, `0x11A70`)

Gli oggetti di una stanza sono quelli elencati nel record della stanza in `DATA` e sono memorizzati in sequenza.
Per ogni oggetto, secondo i flag (`objects[+0x1F]`):

- bit 0 (`0x01`): rettangolo pieno `w*h` pixel;
- bit 1 (`0x02`): sprite mascherato:
  ```
  u32 n; u16 pixels[n];
  u32 m; u8  runs[m]; (padding a 2 byte)
  ```
  I `runs` sono, riga per riga, lunghezze alternate *salta*, *disegna*, *salta*… (si parte sempre da *salta*)
  finché la somma non raggiunge `w`.

### Animazioni delle stanze (`xxyAN`, `0x11C60`)

Per ogni animazione della stanza e per ogni frame (`anims[+5]` frame): se `anims[+0xC] & 2` sprite mascherato
come sopra, altrimenti rettangolo pieno. Rettangolo del frame `f`: `frames[anim_first_frame[anim] + f + 1]`
(`x, y, w, h`); l'elemento `+0` è il riquadro complessivo.

- L'altezza in tabella è indicativa: negli sprite mascherati bisogna continuare a decodificare righe finché
  restano pixel (succede soprattutto per i frame che arrivano al fondo della stanza, `y + h = 300`).
- I frame con rettangolo fuori scala (`1280, 480, 64257, 65057`) sono segnaposto vuoti (`n = 0`).

**Problema noto:** in 18A, 22A, 45A, 82A e 89A la dimensione calcolata non coincide con i dati; qualche
animazione viene gestita in modo diverso. L'estrattore esporta quelle stanze solo in parte.

## Database `DATAx` (`0x1EC90`)

173705 byte, identico in tutte le lingue tranne il giapponese. Viene copiato in 14 tabelle consecutive:

| # | Dimensione | Record | Contenuto |
|---|---|---|---|
| 1 | 0x3960 | 0xD8 | **stanze**: `char name[4]`, `u16 objects[52]` @+4, `u16 anims[23]` @+0x6C, … |
| 2 | 0x7C2E | 0x22 | **oggetti**: `u16 w,h,x,y` @+0, rettangolo cliccabile @+8, punto di arrivo @+0x10, flag @+0x1F |
| 3 | 0x3D0 | | ? |
| 4 | 0x1950 | 0x10 | **animazioni**: frame @+5, flag @+0xC |
| 5 | 0x17C64 | 0x0C | **frame**: `u16 x,y,w,h,?,?` |
| 6–12 | … | | ? (logica di gioco, inventario, azioni) |
| 13 | 0x32A | 2 | primo frame di ogni animazione |
| 14 | 0xF4 | | ? |

## Testi `SENTSx` (`0x1EE30`)

```
u16 speech_index[1087]       ; frase -> clip in SENTENCE.DAT
stringhe terminate da NUL, in gruppi consecutivi:
  590  nomi degli oggetti
  1087 frasi (descrizioni/commenti)
  230  scelte di dialogo e didascalie
  405  nomi interni delle animazioni
  300  testi di sistema
```

Codifica: Windows-1252 (giapponese: Shift-JIS). `@` = a capo. Nei dialoghi `IDnnx` la prima lettera
di ogni battuta indica chi parla (es. `a`, `q`). Le prime 130 voci da 6 byte di `IDnnx` sono la struttura
del dialogo, non ancora decodificata.

## Parlato (`SENTENCE.DAT`, `DIALOGUE.DAT`)

```
char magic[4] = "ARK1"
u32  count
u32  offsets[count]          ; l'ultimo = fine del file
PCM unsigned 8 bit mono, 22050 Hz
```

Il nome del file prende la lingua dall'ultima lettera (`SENTENC` + `E`): questa copia ha il parlato in inglese.
SENTENCE.DAT contiene 1258 clip, DIALOGUE.DAT 2187.

## Filmati `.AN` + `.PCM`

Player `0x1D240(an, pcm)`, decoder dei frame `0x1C240`. Video 320×150 a 256 colori, mostrato in VGA mode 13h
(320×200) con le bande nere.

```
u32 control_size
u8  control[control_size]       ; un record per frame
u8  reserved[0x1400]            ; riempito dal player
per ogni frame: u32 size; u8 data[size]
```

Record di controllo:

```
u8  flags
u16 time                        ; durata = (time & 0x7FFF) / 21 centesimi di secondo (intero)
if flags & 0x08: u16 ?
if flags & 0x20: u16 text_id; u8 args[3]     ; didascalia (tabella dei testi di sistema)
if flags & 0xC0: u8 fade                     ; dissolvenza
if flags & 0x10: u8 palette[768]             ; palette VGA a 6 bit
flags & 0x02: il chunk del frame aggiorna l'immagine
```

Chunk video, delta sul frame precedente da 48000 byte:

- `b & 0x80`: copia `n = b & 0x7F` byte letterali (se `n = 0`, `n` = u16 seguente);
- altrimenti salta `n = b` byte (se `n = 0`, `n` = u16 seguente).

Il primo chunk è un'immagine intera (`80`, u16 48000, pixel).

`.PCM`: audio unsigned 8 bit mono a 11025 Hz, senza intestazione. `SHIPN.AN` usa `SHIP.PCM`.
Con le durate intere il video coincide con l'audio entro l'1–3%. Nell'intro 15 frame hanno il bit `0x8000`
in `time` (probabilmente attesa di sincronizzazione con l'audio): l'estrattore riscala le durate sulla
lunghezza dell'audio.
