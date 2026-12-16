// The setup step for launchers (RecompLauncher): copies the game files from the player's copy of
// the CD into one folder, without a window and without asking anything.
//
//   aotplay --prepare --game=COPY --out FOLDER
//
// COPY is a CD image (ISO, BIN or its CUE, NRG, MDF, IMG: the same ones cdimage.py reads) or a
// folder with the CD's files. Progress goes to stdout as "progress 0.40 Text" lines; a copy that is
// not Ark of Time ends with "wrong-input game <reason>". When FOLDER already holds a finished copy
// of the same COPY, or --game is left out and FOLDER holds a finished copy, it prints
// "progress 1 Already built" and does nothing. Exit code 0 when FOLDER is ready.
#pragma once

int runPrepare(int argc, char** argv);
