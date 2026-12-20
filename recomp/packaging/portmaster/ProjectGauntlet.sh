#!/bin/bash
# PortMaster launcher for ProjectGauntlet (Thunder Force V, Sega Saturn, Japan T-1811G).
# Bring your own disc: put the .cue/.bin in ports/projectgauntlet/disc/.

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR="/$directory/ports/projectgauntlet"
cd "$GAMEDIR"
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

if ! ls "$GAMEDIR"/disc/*.cue >/dev/null 2>&1; then
  echo "ProjectGauntlet: put your Thunder Force V (Japan, T-1811G) .cue/.bin in ports/projectgauntlet/disc/"
  pm_message "Put your Thunder Force V (Japan) .cue/.bin in ports/projectgauntlet/disc/" 2>/dev/null
  sleep 5
  pm_finish 2>/dev/null
  exit 1
fi

if [ ! -f "$GAMEDIR/settings.ini" ]; then
  printf 'bezel=0\nwindow_scale=1\nfullscreen=1\n' > "$GAMEDIR/settings.ini"
fi

export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

$GPTOKEYB "projectgauntlet.${DEVICE_ARCH}" &
pm_platform_helper "$GAMEDIR/projectgauntlet.${DEVICE_ARCH}" 2>/dev/null
./projectgauntlet.${DEVICE_ARCH}

pm_finish
