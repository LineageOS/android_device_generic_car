# AAOS Pre-defined Display Configurations & Skins

This directory provides standardized display configurations and skins for AAOS (Android Automotive OS) emulators.

## Pre-defined Display Configurations

| Preset Name | Resolution | Density | Orientation | Use Case |
| :--- | :--- | :--- | :--- | :--- |
| `standard_landscape` | 1280x768 | 160 dpi | Landscape | Standard AAOS IVI display (Default) |
| `standard_portrait` | 768x1024 | 140 dpi | Portrait | Standard portrait center display |
| `mid_ultrawide` | 1920x720 | 160 dpi | Landscape | Wide panoramic dashboard |
| `highres_landscape` | 2000x974 | 200 dpi | Landscape | High-resolution premium landscape |
| `large_portrait` | 1200x1600 | 180 dpi | Portrait | Large premium portrait center display |

---

## How to Switch Display Configurations

All display presets work with **a single build** of any AAOS emulator target (e.g. `sdk_car_x86_64`, `sdk_car_arm64`). No rebuild is required.

### Method 1: Using the `launch_car.sh` Helper (Recommended)

Source `launch_car.sh` for bash auto-completion, or run it directly:

```bash
# Source the Android build environment
source build/envsetup.sh
lunch sdk_car_x86_64-trunk_staging-userdebug

# (Optional) Source launch_car.sh to enable TAB auto-completion in your shell:
source device/generic/car/tools/launch_car.sh

# Launch with High-Res Landscape (includes cluster display automatically)
launch_car highres_landscape

# Launch with Standard Portrait and clean data
launch_car standard_portrait -wipe-data

# Launch without secondary cluster display
launch_car mid_ultrawide -no-cluster
```

---

### Method 2: Using the `emulator` CLI Directly

Pass `-skindir`, `-skin`, and `-prop qemu.sf.lcd_density`:

```bash
emulator -skindir device/generic/car/emulator/skins \
         -skin <preset_name> \
         -prop qemu.sf.lcd_density=<density>
```

Examples:
```bash
# Standard Portrait (768x1024, 140 dpi)
emulator -skindir device/generic/car/emulator/skins -skin standard_portrait -prop qemu.sf.lcd_density=140

# Large Portrait (1200x1600, 180 dpi)
emulator -skindir device/generic/car/emulator/skins -skin large_portrait -prop qemu.sf.lcd_density=180
```

---

### Method 3: Live Switching via ADB (Without Restarting)

To dynamically resize the active display of a running emulator:

```bash
# Switch to Mid Ultrawide
adb shell wm size 1920x720 && adb shell wm density 160

# Switch to Standard Portrait
adb shell wm size 768x1024 && adb shell wm density 140

# Reset to default
adb shell wm size reset && adb shell wm density reset
```
