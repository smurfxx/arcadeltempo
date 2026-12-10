# aot-tools

Strumenti per estrarre le risorse di **Ark of Time** (1997) dalla propria copia originale del gioco:
primo passo verso un motore nuovo e portabile (Windows, Linux, Android).

Richiede Python 3.10+ con `numpy` e `Pillow`.

```
python extract.py <cartella-gioco> <cartella-output> [--only parti] [--lang lettere]
```

Esempio, dalla cartella `aot-tools`:

```
python extract.py .. ..\extracted --only rooms,objects,texts --lang I
```

Parti: `raw`, `screens`, `rooms`, `objects`, `anims`, `sounds`, `speech`, `texts`, `db`, `movies`, `models`, `rooms3d`.

Per i filmati, se `ffmpeg` è nel PATH vengono creati file MP4 con l'audio; altrimenti frame PNG, WAV e `timing.json`.

`models` scrive `HOMMO` e `PALOMB` come un OBJ per posa (`frames/000.obj`…) con MTL e texture PNG;
`rooms3d` scrive per ogni stanza un JSON con camera, luci, limiti e pannelli, più le palette in PNG.

Lingue: `E` inglese, `F` francese, `G` tedesco, `I` italiano, `J` giapponese, `S` spagnolo.

I file del gioco vengono solo letti. L'output contiene materiale protetto da copyright:
è per uso personale e non va ridistribuito.

I formati e lo stato del reverse engineering sono descritti in [FORMATS.md](FORMATS.md).

## Motore

La cartella [`engine/`](engine/README.md) contiene il nuovo motore in C++17 + SDL2: per ora un visualizzatore
di stanze che legge direttamente i file originali.

## Struttura

| File | Contenuto |
|---|---|
| `aot/taf.py` | lettura degli archivi `.TAF` |
| `aot/fastfood.py` | decompressore FA57F00D |
| `aot/gfx.py` | immagini RGB555 e sprite mascherati |
| `aot/db.py` | database `DATAx` e testi `SENTSx` |
| `aot/audio.py` | banche del parlato `ARK1` e scrittura WAV |
| `aot/movie.py` | filmati `.AN`/`.PCM` |
| `aot/model3d.py` | modelli 3D, UV, dati 3D delle stanze |
| `extract.py` | riga di comando |
