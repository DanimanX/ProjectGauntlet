#!/bin/bash
# PortMaster launcher for FireHearth (Magic Knight Rayearth, Sega Saturn, USA).
# Bring your own disc: put the .cue/.bin in ports/firehearth/disc/.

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

GAMEDIR="/$directory/ports/firehearth"
cd "$GAMEDIR"
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

if ! ls "$GAMEDIR"/disc/*.cue >/dev/null 2>&1; then
  echo "FireHearth: put your Magic Knight Rayearth (USA) .cue/.bin in ports/firehearth/disc/"
  pm_message "Put your Magic Knight Rayearth (USA) .cue/.bin in ports/firehearth/disc/" 2>/dev/null
  sleep 5
  pm_finish 2>/dev/null
  exit 1
fi

# First start: the menu's 1x software picture and no bezel suit small screens.
if [ ! -f "$GAMEDIR/settings.ini" ]; then
  printf 'bezel=0\nwindow_scale=1\nfullscreen=1\n' > "$GAMEDIR/settings.ini"
fi

export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

# Select+Start opens FireHearth's menu (Quit is in its SYSTEM tab); gptokeyb is only the
# hotkey kill switch.
$GPTOKEYB "firehearth.${DEVICE_ARCH}" &
pm_platform_helper "$GAMEDIR/firehearth.${DEVICE_ARCH}" 2>/dev/null
./firehearth.${DEVICE_ARCH}

pm_finish
