ARK OF TIME - arcadeltempo
==========================

An unofficial fan port of Ark of Time (Trecision, 1997) for Windows, Linux and Steam Deck.
It runs the original game, which is NOT included: you need your own copy of the CD.
Full instructions: https://github.com/smurfxx/arcadeltempo
(Italiano: LEGGIMI.txt)


1. THE GAME FILES
   You need the COMPLETE DOS VERSION of the CD (tested with AOT.EX_ version 1.00M): all
   79 files, with the speech (DIALOGUE.DAT, SENTENCE.DAT) and the movies (.AN, .PCM).
   "Ripped" or cut-down versions, without movies or speech, recompressed or renamed, are not
   supported.

   Copy all the contents of the original CD (AOT.EX_, AOTS.TAF, AOT0.TAF, ... DIALOGUE.DAT,
   the .AN and .PCM files: about 520 MB) into the folder "gioco" you find here ("gioco" is
   Italian for "game"; a folder named "game" works as well).
   Upper and lower case do not matter. The files must be right inside the folder.

   From a CD image (ISO, NRG, BIN/CUE, MDF, IMG) with Python 3:
       python3 cdimage.py Ark_of_time.nrg gioco          (Linux, Steam Deck)
       py cdimage.py Ark_of_time.nrg gioco               (Windows)


2. STARTING
   Windows ..... double-click aotplay.exe
                 ("Windows protected your PC": More info > Run anyway)
   Linux ....... ArkOfTime.sh
   Steam Deck .. in Desktop Mode: Steam > Add a Game > Add a Non-Steam Game > Browse >
                 ArkOfTime.sh (filter: All files). Then in Gaming Mode it is in the library,
                 under "Non-Steam". If the buttons do nothing, pick the "Gamepad" controller
                 layout.

   Options (in a shortcut on Windows, or in Steam's Launch Options):
       --lang E       English texts (I Italian, F French, G German, S Spanish, J Japanese)
       --fullscreen   full screen                --nosound   no sound
   Without --lang the system's language is used.


3. CONTROLS
   Keyboard and mouse        Controller             Action
   Mouse                     Sticks (d-pad: slow)   move the pointer
   Left click                A                      walk, choose
   Right click               B                      interact, talk
   Esc                       View / Back            skip the movie, ask to quit
   Y / N                     Y / X                  yes / no to the quit question
   F1                        LB                     movie subtitles
   F12                       Menu / Start           menu: saves, controls, options, quit
   Ctrl+S / Ctrl+L           RB (save)              save / load the quick slot
   F11, Alt+Enter            -                      window or full screen
   Holding LT slows the pointer down. The Steam Deck's trackpad and touch screen work as a mouse.


4. SAVES AND PROBLEMS
   Saves, settings and the log (aotplay.log) are in:
       Windows ............. %APPDATA%\arcadeltempo\ArkOfTime
       Linux, Steam Deck ... ~/.local/share/arcadeltempo/ArkOfTime
   If the game does not start, look at aotplay.log and report the problem at
   https://github.com/smurfxx/arcadeltempo/issues with that file attached.


5. LICENCE AND LEGAL NOTES
   arcadeltempo is free software under the GNU GPL version 3 (LICENSE.txt); the source code is
   at https://github.com/smurfxx/arcadeltempo. It comes as it is, without any warranty.
   A free, unofficial fan project, not affiliated with or endorsed by the rights holders of
   Ark of Time, which belongs to its respective owners. It contains no game files: do not share
   the CD files.
