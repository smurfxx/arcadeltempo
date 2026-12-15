# Ark of Time (1997) — formati dei file

Ricostruiti dall'eseguibile `AOT.EX_` (versione 1.00M). Gli indirizzi sono quelli
dell'oggetto codice LE una volta caricato (base `0x10000`; offset nel file = indirizzo − `0x10000` + `0x2CE00`).
Tutti i valori sono little endian.

| Stato | Formato |
|---|---|
| ✅ completo | TAF, compressione FA57F00D, sfondi, oggetti, effetti sonori, parlato, testi, filmati, modelli 3D `HOMMO`/`PALOMB` con texture |
| 🟡 parziale | animazioni delle stanze (5 stanze su 66 non tornano), dialoghi `IDxx` (stringhe sì, struttura no), tabelle di `DATA` diverse da stanze/oggetti/animazioni, dati 3D delle stanze (camera, luci, pannelli, palette e pose sì; vertici extra delle pose con oggetto e collegamento pose → azioni no), texture di `PALOMB` |
| ❌ da fare | `INST3D` (installatore), font, icone, cursore |

Il codice Python che legge questi formati (`extract.py` e il pacchetto `aot/`):

| File | Contenuto |
|---|---|
| `aot/taf.py` | lettura degli archivi `.TAF` |
| `aot/fastfood.py` | decompressore FA57F00D |
| `aot/gfx.py` | immagini RGB555 e sprite mascherati |
| `aot/db.py` | database `DATAx` e testi `SENTSx` |
| `aot/audio.py` | banche del parlato `ARK1` e scrittura WAV |
| `aot/movie.py` | filmati `.AN`/`.PCM` |
| `aot/model3d.py` | modelli 3D, UV, dati 3D delle stanze |
| `extract.py` | riga di comando: `python3 extract.py CARTELLA_GIOCO USCITA [--only parti] [--lang lettere]` |
| `cdimage.py` | file di un'immagine del CD (ISO 9660 in ISO, NRG, BIN/CUE, MDF), solo libreria standard |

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

## Dati 3D

Il protagonista è un modello 3D a triangoli con animazione per vertici (nessuno scheletro), disegnato
sopra lo sfondo prerenderizzato con la camera della stanza. Il codice è in `aot/model3d.py`.

### Modelli `HOMMO` e `PALOMB` (`AOT0`, loader `0x11550`)

`HOMMO` è Simon (330 vertici, 104 pose, 656 facce); `PALOMB` è Simon con lo scafandro (365 vertici,
39 pose, 692 facce).

| Campo | Tipo |
|---|---|
| nverts, nframes | u32, u32 |
| pose × nframes | u32 n, poi n vertici |
| nfaces | u32 |
| facce | u16 a, b, c, materiale |

Vertice (12 byte): `i16 x, y, z` in unità modello (16 = 1 unità del mondo, y verso l'alto, piedi a 0),
poi `i16 nx, ny, nz`, cioè la normale × 16384.

### Texture (`TEXTURES`, tabella cablata in `0x10A70`)

`TEXTURES` contiene 69057 byte di indici a 8 bit, senza intestazione. La tabella delle texture è
scritta dal codice in `0x1AD40` (record da 0x14 byte: `u16 w, h, angolo; u32 ptr; u32 0; u8 flag`).

| Materiale | w×h | Mappatura | Offset |
|---|---|---|---|
| 1 | 120×57 | cilindrica (testa, 6 fotogrammi di labiale consecutivi) | 0 |
| 5 | 82×51 | planare | 41040 |
| 7 | 80×63 | planare | 45222 |
| 0 | 52×57 | planare Z | 50262 |
| 8 | 51×127 | planare | 53226 |
| 4 | 93×92 | cilindrica | 59703 |
| 11 | 42×19 | planare | 68259 |

Le UV non sono nei file. Le calcola `0x27D20` all'avvio, sulla posa 0, per ogni materiale:

- v = (h−1)·(ymax−y)/(ymax−ymin), con il bounding box dei vertici di quel materiale;
- se `flag & 0xFE` vale 4 (cilindrica): u = (w−1)·(atan2(x, z) + angolo) / 2π;
- se vale 2 (planare X): u = (w−1)·(xmax−x)/(xmax−xmin);
- altrimenti (planare Z): u = (w−1)·(zmax−z)/(zmax−zmin).

Il risultato va in `0x369A0` (12 byte per faccia: u,v × 3). Le facce di materiali senza texture
usano una rampa di colore piatta (`0x22554`).

### Dati della stanza (`xxy3D`, `xxy3D1`, … in `AOT31`–`AOT34`, loader `0x2BBB0`)

Le parti si concatenano come per gli oggetti. L'archivio è `AOT3` + `'1' + (cifra−1)/2`.

| Campo | Tipo |
|---|---|
| camera | 13 × i32: posizione (16.16), matrice 3×3 (/512, righe = assi), focale (16.16, ≈774) |
| nlights + luci | u32, poi 28 byte ciascuna: posizione (16.16), direzione (/16384), valore |
| limiti | 6 × f32: xmin, xmax, ymin, ymax, zmin, zmax |
| npanels + pannelli | u32, poi 10 × f32 ciascuno: 4 angoli (x, z), ymin, ymax (pavimento/ostacoli) |
| rampe piatte (opz.) | u16[20][362] RGB555: colore di ogni materiale senza texture, dal chiaro allo scuro |
| palette texture (opz.) | u16[256][91] RGB555: indice del texel × livello di luce |
| pose d'azione | fino alla fine: u32 n, n vertici; se n ≠ vertici del modello, u32 m e m facce extra |

Proiezione: c = R·(p − pos); x = 320 + f·cx/cz, y = 150 + f·cy/cz (per le stanze larghe 1280 il centro
è 640). Tutte le 79 stanze si leggono fino all'ultimo byte. `1AA` usa `PALOMB` (365 vertici);
le altre `HOMMO`. Le pose con n ≠ 330 sembrano contenere il personaggio più un oggetto che tiene in mano (da verificare).
Le stanze piccole (`00A`, `12B`, …) non hanno rampe, palette né pose.

## Logica di gioco (prime osservazioni)

`0x1EC90` copia le 14 tabelle di `DATA` a indirizzi fissi (offset relativi all'oggetto dati):

| Tabella | Indirizzo | | Tabella | Indirizzo |
|---|---|---|---|---|
| stanze (0xD8) | `0x51B58` | | 8 | `0x4EC20` |
| oggetti (0x22) | `0x73B0C` | | 9 | `0x4CD30` |
| 3 | `0x50F78` | | 10 | `0x57748` |
| animazioni (0x10) | `0x554B8` | | 11 (fotogrammi per azione) | `0x72AC8` |
| fotogrammi (0xC) | `0x5AE64` | | 12 | `0x4EE78` |
| 6 | `0x7B785` | | primo fotogramma | `0x72F64` |
| 7 | `0x4D4B0` | | 14 | `0x230AC` |

Nel record oggetto l'indice è anche l'indice del nome nel gruppo `objects` di `SENTSx`. Altri campi:
`+0x08..0x0F` area cliccabile (x0, y0, x1, y1) per gli oggetti senza sprite, `+0x10` punto di arrivo
(x, y), `+0x16`/`+0x18` frasi (le prime due frasi dell'oggetto, in ordine di stesura), `+0x1D` e `+0x1F` flag
(`0x1F` & 3 = tipo di sprite). Da confermare.

**La logica non è uno script nei dati: è codice C compilato.** Ci sono circa 3000 accessi a oggetti
precisi (flag `+0x1D` e `+0x1F` soprattutto), concentrati in poche funzioni enormi: `0x4A6F5`
(13 KB, inizializzazione dello stato), `0x3BFA5` (13 KB), `0x367A5`, `0x33AC5`, `0x3AAE8`, `0x42CFC`…
In tutto circa 165 KB di codice. Il codice non è ottimizzato e usa un 386 + x87 semplice (192 mnemonici);
verso l'hardware ci sono solo circa 100 `int 21h`, 46 `int 31h` (DPMI) e 31 `in`/`out`.

### Struttura del programma

- Punto di ingresso LE: `0x4E688` (avvio del runtime Watcom), che chiama `main` = `0x31BD4` e poi `exit` (`0x4E500`).
- `main`: argomenti e cartella, poi `0x10110`, `0x105E0` (grafica e tabella texture in `0x10A70`), `0x31D92`,
  `0x48F20`, `0x31ED8`; ciclo principale `0x32221`; chiusura `0x10F30`.
- `0x32115` smista gli eventi verso le funzioni di logica (`0x4160B`, `0x42CFC`, `0x45450`, `0x4246A`…).
- `0x4A7F2` è il reset "nuova partita": 1751 istruzioni senza chiamate che riscrivono la tabella 14 e i campi degli
  oggetti. I valori coincidono byte per byte con quelli di `DATA` (verificato eseguendola nella VM del motore).
- `0x4E968` è `__CHK` (controllo dello stack, `ret 4`), `0x1B5B0` il decompressore
  (`eax` = dati compressi, `edx` = lunghezza, `ebx` = destinazione).

### Ambiente DOS richiesto

Ricavato avviando il gioco nella VM (`aotvm boot`):

- avvio Watcom: `int 21h AH=30h` (con `ebx='PHAR'`), poi `AX=FF00h DX=0078h` per riconoscere DOS/4GW, `int 31h/0006h`
  per la base di `DS`, PSP in `ES`, ambiente al PSP `+0x2C`;
- `0x10110` legge `AOT.INI` (13 byte: sei `u16` copiati in dati `+0x20..+0x2A`, poi la lettera del CD-ROM in
  `+0x232A2`), poi un byte con la lingua; senza file stampa "Installation error!" ed esce. La lingua è in dati
  `+0x57740`: vale 100 nell'eseguibile, diventa 2 (inglese) e poi viene letta dal 14° byte di `AOT.INI`
  (1 J, 2 E, 3 S, 4 I, 5 G, 6 F; `0x11020` sceglie anche i messaggi di errore); sceglie la lettera dei file `DATAx`/`SENTSx` dalla tabella `"EJESIGFE"` in dati `+0x1018B`;
- poi `DIG.INI` (driver audio Miles: se manca, niente suono), un gestore dell'IRQ 1 (`0x1E620`, porta `0x60`),
  modo 13h per il logo e `INTRO.AN`, VESA `110h` (640×480×15 bit, finestra a banchi da 64 KB a `0xA0000`),
  `int 33h/0Ch` con gestore `0x14EA0` (salva x, y e pulsanti in dati `+0x29C`, `+0x2A0`, `+0x284/+0x288`; la posizione
  viene divisa per i fattori in `+0x2A8`/`+0x2AA`, cioè 8);
- filmati (`0x1D2A0`): i sottotitoli del filmato iniziale sono tabelle di voci da 0x18 byte (quattro righe, inizio e
  fine in tick da ~1/200 s) in dati `+0x300` (E), `+0x870` (S), `+0xDC8` (I), `+0x1338` (G), `+0x18A8` (F), scelte con
  la lingua; vengono mostrati solo se `[ebp-1Ch]` è 0, cioè senza audio, e il tasto F1 (codice `0xF1`) li alterna;
- tempo: `0x1F18E` legge il contatore 0 del PIT dopo il latch e vi aggiunge il contatore BIOS `0040:006C` × 256.

### Audio (Miles Sound System 3.50F)

- Attivo se `DIG.INI` si apre (`0x103DF`: byte `+0x232A4` = 3) e se `AOT.INI` ha il suono acceso (`+0x22`).
- `0x18F80` inizializza: `AIL_startup`, quattro `AIL_set_preference`, `AIL_install_DIG_INI`, sei canali
  (`AIL_allocate_sample_handle` → dati `+0x26B48`), un timer a 5000 µs con callback `0x18D20` (`ret 4`) che
  incrementa `+0x273B8` (usato come orologio) e fa salire o scendere i volumi.
- L'API usa la convenzione cdecl (argomenti sullo stack, li toglie il chiamante). Indirizzi dei wrapper `AIL_*`:
  `startup 0x56B90`, `install_DIG_INI 0x54ED0`, `allocate_sample_handle 0x54C10`, `release 0x54A40`,
  `init_sample 0x54990`, `set_sample_address 0x547A0`, `set_sample_type 0x546D0`, `start/stop/resume/end 0x54620/
  0x54570/0x544C0/0x54410`, `set_playback_rate 0x54350`, `set_volume 0x54290`, `set_pan 0x541D0`,
  `set_loop_count 0x54110`, `sample_status 0x53F40`, `sample_buffer_ready 0x534E0`, `load_sample_buffer 0x533F0`,
  timer `0x55A50`…`0x55310`.
- Streaming (`0x1A040`): file aperto, `AIL_init_sample`, tipo 0 (8 bit mono senza segno), 22 050 Hz, poi a ogni giro
  del ciclo principale (`0x19FF0` → `0x19EF0`) un blocco letto e passato a `AIL_load_sample_buffer`. Per fermarlo il
  gioco chiama `AIL_release_sample_handle` e poi riusa lo stesso handle: un handle rilasciato deve restare valido.
- Parlato: `DIALOGUE.DAT` (nome `"%c:\%s%c.DAT"` con la lettera della lingua), con gli intervalli in dati `+0x256F0`;
  il testo resta a schermo finché il campione suona.

