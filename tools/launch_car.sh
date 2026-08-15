#!/bin/bash
#
# Copyright (C) 2026 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

function launch_car() {
    local PRESET="${1:-}"

    if [ "$PRESET" == "-h" ] || [ "$PRESET" == "--help" ] || [ "$PRESET" == "-help" ] || [ "$PRESET" == "help" ]; then
        echo "Usage: launch_car [preset_name] [emulator_options...]"
        echo ""
        echo "Available Display Presets:"
        echo "  standard_landscape   1280x768   @ 160 dpi (Default)"
        echo "  standard_portrait    768x1024   @ 140 dpi"
        echo "  mid_ultrawide        1920x720   @ 160 dpi"
        echo "  highres_landscape    2000x974   @ 200 dpi"
        echo "  large_portrait       1200x1600  @ 180 dpi"
        echo ""
        echo "Examples:"
        echo "  launch_car standard_landscape"
        echo "  launch_car standard_portrait -wipe-data"
        echo "  launch_car mid_ultrawide -no-window"
        echo "  launch_car -no-window -wipe-data"
        echo "  launch_car large_portrait -writable-system"
        echo "  launch_car highres_landscape -no-cluster"
        return 0
    fi

    if [[ "$PRESET" == -* ]]; then
        PRESET=""
    elif [ -n "$PRESET" ]; then
        shift
    fi

    # Determine Android root directory
    local TOP="${ANDROID_BUILD_TOP:-}"
    if [ -z "$TOP" ]; then
        # Try relative to script directory
        local SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
        TOP="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
    fi

    local SKIN_DIR="$TOP/device/generic/car/emulator/skins"
    local DENSITY=""
    local ORIENTATION=""

    case "$PRESET" in
        standard_landscape|"")
            PRESET="standard_landscape"
            DENSITY=160
            ORIENTATION="landscape"
            ;;
        standard_portrait)
            DENSITY=140
            ORIENTATION="portrait"
            ;;
        mid_ultrawide)
            DENSITY=160
            ORIENTATION="landscape"
            ;;
        highres_landscape)
            DENSITY=200
            ORIENTATION="landscape"
            ;;
        large_portrait)
            DENSITY=180
            ORIENTATION="portrait"
            ;;
        *)
            echo "Unknown display preset: '$PRESET'" >&2
            echo "Run 'launch_car --help' for available presets." >&2
            return 1
            ;;
    esac

    if ! command -v emulator &> /dev/null; then
        echo "Error: 'emulator' command not found. Please run 'source build/envsetup.sh && lunch <target>' first." >&2
        return 1
    fi

    # Configure instrument cluster display (Display 1)
    local CLUSTER_ARGS=()
    local EMU_ARGS=()
    local disable_cluster=false
    local has_multidisplay=false
    local arg
    for arg in "$@"; do
        if [[ "$arg" == "-no-cluster" ]]; then
            disable_cluster=true
        else
            EMU_ARGS+=("$arg")
            if [[ "$arg" == "-multidisplay" ]]; then
                has_multidisplay=true
            fi
        fi
    done

    if [ "$disable_cluster" = true ]; then
        CLUSTER_ARGS=(-multidisplay 1,0,0,0,0)
    elif [ "$has_multidisplay" = false ]; then
        CLUSTER_ARGS=(-multidisplay 1,528,792,160,1352)
    fi

    echo "============================================================"
    echo " Launching AAOS Emulator with [$PRESET] ($DENSITY dpi, $ORIENTATION)"
    echo " Skin directory: $SKIN_DIR"
    if [ "$disable_cluster" = false ] && [ "${#CLUSTER_ARGS[@]}" -gt 0 ]; then
        echo " Cluster display: 528x792 @ 160 dpi"
    fi
    echo "============================================================"

    emulator -skindir "$SKIN_DIR" \
             -skin "$PRESET" \
             -prop qemu.sf.lcd_density="$DENSITY" \
             -prop hw.initialOrientation="$ORIENTATION" \
             "${CLUSTER_ARGS[@]}" \
             "${EMU_ARGS[@]}"
}

# Bash auto-completion for display presets and emulator options
function _launch_car_complete() {
    local cur="${COMP_WORDS[COMP_CWORD]:-}"
    local presets="standard_landscape standard_portrait mid_ultrawide highres_landscape large_portrait"
    local options="-wipe-data -writable-system -no-window -no-snapshot -show-kernel -selinux -verbose -cores -memory -no-cluster -multidisplay -help --help"

    if [ "${COMP_CWORD}" -eq 1 ]; then
        COMPREPLY=( $(compgen -W "${presets} ${options}" -- "${cur}") )
    else
        COMPREPLY=( $(compgen -W "${options}" -- "${cur}") )
    fi
}

# Register completion if running in an interactive bash shell supporting complete
if command -v complete &> /dev/null; then
    complete -F _launch_car_complete launch_car
    complete -F _launch_car_complete launch_car.sh
    complete -F _launch_car_complete ./launch_car.sh
    complete -F _launch_car_complete ./device/generic/car/tools/launch_car.sh
fi

# If executed directly as a script (not sourced)
if [[ "${BASH_SOURCE[0]}" == "${0}" ]]; then
    launch_car "$@"
fi
