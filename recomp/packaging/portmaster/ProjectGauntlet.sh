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
elif [ -f "/mnt/SDCARD/App/PortMaster/control.txt" ]; then
  controlfolder="/mnt/SDCARD/App/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

[ -f "$controlfolder/control.txt" ] && source "$controlfolder/control.txt"
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls 2>/dev/null || true

DEVICE_ARCH="${DEVICE_ARCH:-$(uname -m)}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
if [ -n "$directory" ] && [ -d "/$directory/ports/projectgauntlet" ]; then
  GAMEDIR="/$directory/ports/projectgauntlet"
else
  GAMEDIR="$SCRIPT_DIR/projectgauntlet"
fi
cd "$GAMEDIR" || exit 1
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

if ! ls "$GAMEDIR"/disc/*.cue >/dev/null 2>&1; then
  echo "ProjectGauntlet: put your Thunder Force V (Japan, T-1811G) .cue/.bin in ports/projectgauntlet/disc/"
  pm_message "Put your Thunder Force V (Japan) .cue/.bin in ports/projectgauntlet/disc/" 2>/dev/null || true
  sleep 5
  pm_finish 2>/dev/null || true
  exit 1
fi

if [ ! -f "$GAMEDIR/settings.ini" ]; then
  printf 'bezel=0\nbezel_anim=0\nbezel_hud=0\naspect=2\nwindow_scale=1\nfullscreen=1\nhd_textures=0\naudio_remaster=0\n' > "$GAMEDIR/settings.ini"
fi

# Unlock performance governor @ max frequency (TrimUI Smart Pro 2.0 GHz / RG34XX H700 1.7 GHz), restored on exit
CPU_GOV="/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"
CPU_MAX="/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq"
CPU_HW_MAX=$(cat /sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq 2>/dev/null || echo 2000000)
OLD_GOV=$(cat "$CPU_GOV" 2>/dev/null || true)
OLD_MAX=$(cat "$CPU_MAX" 2>/dev/null || true)
if [ -e "$CPU_GOV" ]; then
  chmod a+w "$CPU_GOV" "$CPU_MAX" 2>/dev/null || true
  echo performance > "$CPU_GOV" 2>/dev/null || true
  echo "$CPU_HW_MAX" > "$CPU_MAX" 2>/dev/null || true
fi
restore_cpu() {
  [ -n "$OLD_GOV" ] && echo "$OLD_GOV" > "$CPU_GOV" 2>/dev/null || true
  [ -n "$OLD_MAX" ] && echo "$OLD_MAX" > "$CPU_MAX" 2>/dev/null || true
}
trap restore_cpu EXIT

export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
[ -f "$GAMEDIR/gamecontrollerdb.txt" ] && export SDL_GAMECONTROLLERCONFIG_FILE="$GAMEDIR/gamecontrollerdb.txt"
if [ -n "$sdl_controllerconfig" ]; then
  export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
fi
if [ -z "$SDL_GAMECONTROLLERCONFIG" ]; then
  export SDL_GAMECONTROLLERCONFIG="19000000010000000100000000010000,Anbernic RG34XX Controller,platform:Linux,b:b3,a:b4,dpdown:h0.4,leftx:a0,lefty:a1,lefttrigger:b12,dpleft:h0.8,rightshoulder:b8,leftshoulder:b7,righttrigger:b13,dpright:h0.2,back:b9,start:b10,dpup:h0.1,y:b6,x:b5,guide:b11,"
fi

[ -n "$GPTOKEYB" ] && $GPTOKEYB "projectgauntlet.${DEVICE_ARCH}" &
pm_platform_helper "$GAMEDIR/projectgauntlet.${DEVICE_ARCH}" 2>/dev/null || true
chmod +x "./projectgauntlet.${DEVICE_ARCH}" 2>/dev/null || true
./projectgauntlet.${DEVICE_ARCH}

pm_finish 2>/dev/null || true
