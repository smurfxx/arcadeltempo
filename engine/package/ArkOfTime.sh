#!/bin/sh
# Ark of Time (aotplay) on the Steam Deck or another Linux PC.
# In Steam: "Add a Non-Steam Game", choose this file. Any argument is passed to aotplay
# (for example --lang I, or --nosound).
#
# The game files (the contents of the original CD) are looked for in, in this order:
#   $AOT_GAME_DIR, <this folder>/gioco, <this folder>/game, ~/Games/ArkOfTime, ~/giochi/ArkOfTime,
#   a mounted CD or SD card under /run/media.
# What the player prints goes to ~/.local/share/arcadeltempo/ArkOfTime/aotplay.log.

here="$(cd "$(dirname "$0")" && pwd)"

has_game() {
    [ -d "$1" ] && [ -n "$(find "$1" -maxdepth 1 -iname 'aot.ex_' 2>/dev/null | head -n 1)" ]
}

game="${AOT_GAME_DIR:-}"
if [ -z "$game" ] || ! has_game "$game"; then
    game=""
    for d in "$here/gioco" "$here/game" "$HOME/Games/ArkOfTime" "$HOME/giochi/ArkOfTime" \
             /run/media/*/* /run/media/*/*/* /media/*/* /mnt/*; do
        if has_game "$d"; then
            game="$d"
            break
        fi
    done
fi

if [ -z "$game" ]; then
    case "${LANG:-}" in
        it*) msg="File di Ark of Time non trovati.

Copia il contenuto del CD originale (AOT.EX_, AOTS.TAF, ...) nella cartella:
$here/gioco" ;;
        *) msg="Ark of Time game files not found.

Copy the contents of the original CD (AOT.EX_, AOTS.TAF, ...) into the folder:
$here/game" ;;
    esac
    echo "$msg" >&2
    if command -v zenity >/dev/null 2>&1; then
        zenity --error --no-wrap --title="Ark of Time" --text="$msg"
    elif command -v kdialog >/dev/null 2>&1; then
        kdialog --title "Ark of Time" --error "$msg"
    fi
    exit 1
fi

logdir="${XDG_DATA_HOME:-$HOME/.local/share}/arcadeltempo/ArkOfTime"
mkdir -p "$logdir"
# the bundled SDL2 (lib/) is found through the binary's RPATH; SDL3, which sdl2-compat loads
# at run time, only through the library path
if [ -d "$here/lib" ]; then
    export LD_LIBRARY_PATH="$here/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
exec "$here/aotplay" "$game" "$@" >"$logdir/aotplay.log" 2>&1
