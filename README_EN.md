<div align="center">

<img src="icon.jpg" width="128" height="128" alt="SwitchFlipClock Logo" />

# SwitchFlipClock

**Always-On Flip Clock & Timer for Nintendo Switch (Atmosphère)**

[简体中文](README.md) | **English**

![Platform](https://img.shields.io/badge/Platform-Nintendo%20Switch%20(libnx)-E60012?style=flat-square)
![Version](https://img.shields.io/badge/Version-v1.1.0-F59E0B?style=flat-square)
![Resolution](https://img.shields.io/badge/Display-1280%C3%97720%20Safe%20Area-38BDF8?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-34D399?style=flat-square)

</div>

---

**SwitchFlipClock** is an always-on desk flip clock built for modded Nintendo Switch consoles. Powered by **SDL2 / SDL2_ttf / SDL_Audio** and **libnx**, it centers around three core pillars — **Long-Term Target Countdown**, **`ZR` Quick Timer**, and **OLED Screen Care** — paired with crisp `165ms` gravity-snapped flip mechanics and smooth handheld backlight control.

---

## Core Features

| Pillar | Details |
| --- | --- |
| **Target Countdown (Long-Term Schedule)** | Toggleable goal countdown with custom title input via the Switch software keyboard (`swkbd`), live **D / H / M / S** readout, 5 date formats (including `YYMMDD`), and auto-hide upon expiration. Stacks cleanly with the Quick Timer inside the bottom dock (`ZL` or touch swipe to swap). |
| **Quick Timer (`ZR` Focus Timer)** | Dedicated large-digit timer (`00 H  15 M  00 S`, `L / R` unit selection, one-row `5m / 10m / 15m / 30m / 1h / 2h` presets) with a live bottom progress bar, 4 synthesized `SDL_QueueAudio` chimes (`Soft Chime`, `Double Bell`, `Academy Bell`, `Muted`), smooth enter/dismiss transitions, and instant `-` stop. |
| **OLED Care & Burn-In Mitigations** | Keep-Awake switch + 3 Guard tiers (`Off` / `Standard Shift` / `Strict Guard`). Safely queries `setsysGetProductModel` to detect **Switch OLED (`Aula`)** for high-risk or high-brightness warnings (silent on LCD consoles). Strict mode enforces pure `#000000` canvas, lower luminance contrast, 30s pixel orbit shifts, **vertical Clock ↔ Dock swap every 20 minutes** (`780ms` ease-in-out), idle HUD hiding/dimming, and hold `L / R` brightness control. |
| **Split-Flap Display & Customization** | **`165ms` gravity-accelerated flip animation** with subtle vertical motion blur and soft digit glow, plus a crisp **2-second colon blink**. Includes 3 curated themes (**Classic Gold**, **Midnight Glass**, **Warm Espresso**), unified Switch UI sans-serif + 4 clock fonts (`Condensed`, `Serif`, `Mono Bold`, `7-Segment`), custom `.ttf / .otf` font loading, Minimal HUD toggle, and bilingual `English / 简体中文` Settings. |

---

## Controls

### Main Screen
| Input | Action |
| --- | --- |
| `A` | Open 2-level `Settings` modal |
| `B` | Cycle Clock Digit Font |
| `X` | Cycle 3 color themes |
| `Y` / `Tap Empty Area` | Silently toggle Minimal HUD (hides status pills & bottom hints) |
| `ZR` | Open `Quick Timer` modal |
| `ZL` / `Touch Swipe` | Swap Long-Term Countdown / Quick Timer card |
| `-` | Cancel active Quick Timer with dismiss animation |
| `L` / `R` | Tap or **hold** for smooth handheld brightness control + floating HUD bar |
| `+` | Exit cleanly and restore system auto-sleep & original brightness |

### Quick Timer Modal (`ZR`)
| Input | Action |
| --- | --- |
| `D-Pad ↑` / `↓` | Move focus across Time Well / Preset Row / Alert Sound Bar |
| `L` / `R` | Switch active unit (**H / M / S**) inside Time Well |
| `D-Pad ←` / `→` | Adjust digit value, pick preset, or change alert chime (hold to repeat) |
| `A` / `X` / `Y` | `A` Start or Pause · `X` Test Chime · `Y` Reset to Preset |
| `-` / `B` / `ZR` | `-` Stop active timer · `B` / `ZR` Close modal |

---

## Installation & Configuration

1. Copy `SwitchFlipClock.nro` to your microSD card:
   `sdmc:/switch/SwitchFlipClock.nro`
2. Launch via hbmenu (Album or Title Override).
3. On first launch, `sdmc:/config/SwitchFlipClock/` is created automatically:
   - `config.ini` (see [`config.example.ini`](config.example.ini) for all keys)
   - `fonts/` (drop custom `.ttf` / `.otf` clock digit fonts here)

---

## Building from Source

### Option 1: GitHub Actions (Automatic CI)
Pushing to GitHub triggers [`.github/workflows/build.yml`](.github/workflows/build.yml) in the official `devkitpro/devkita64` container, automatically fetching the 3 open-source clock fonts and producing `SwitchFlipClock.nro` under **Actions → Artifacts**.

### Option 2: Local Windows Build (MSYS2 + devkitPro)
1. Install [MSYS2](https://www.msys2.org/), configure `[dkp-libs]` / `[dkp-windows]` + keyring, and install dependencies:
   ```bash
   pacman -S --noconfirm make pkg-config switch-dev switch-pkg-config switch-sdl2 switch-sdl2_ttf
   ```
2. Optionally place `clock_oswald.ttf`, `clock_serif.ttf`, `clock_mono.ttf` under `romfs/fonts/` (falls back cleanly to Switch shared font if omitted).
3. With `DEVKITPRO=/opt/devkitpro`, compile:
   ```bash
   make -j$(nproc)
   ```

---

## OLED Care & FAQ

> **Daily Care Tip**: On Switch OLED, enable **`Strict Guard`**, keep indoor brightness around **15% – 35%** (`L` key), and put the console to sleep when stepping away.

### 1. Has Burn-In Protection Been Long-Term Hardware Endurance Tested?
**No multi-thousand-hour laboratory OLED aging test has been conducted. Do not treat this software as a hardware guarantee against burn-in.**
- Pixel orbit shifting, 20-minute vertical layout swaps, `#000000` black backgrounds, soft edge glow, and idle dimming are **software mitigation measures** designed to reduce prolonged static high-luminance duty cycles on fixed subpixels.
- By physics, **no software can guarantee 100% immunity against OLED aging or burn-in** under continuous display. You assume all hardware risk when using Always-On mode.

### 2. How Do I Install a Home Menu Shortcut Icon?
Installing unsigned NSP forwarders modifies the Horizon installed-title database and carries a **high console ban risk on SysNAND**. To remain 100% clean and non-invasive, **SwitchFlipClock** ships strictly as a standalone `.nro` homebrew. If you run a strictly **offline EmuNAND**, you may generate a forwarder externally at your own risk.

---

## Changelog & License

- **v1.1.0**: Focused around Target Countdown, Quick Timer & OLED Care; 3 themes, 4 clock fonts (unified system UI font), `165ms` gravity split-flap with motion blur, 2s colon blink, Hero `ZR` Quick Timer (`SDL_QueueAudio` chimes), layered Dock (`ZL` / touch swipe + animated `-` stop), floating Brightness HUD, 20-min Up/Down Dynamic Dial, read-only OLED `Aula` alerts, and bilingual Settings.
- Released under the **[MIT License](LICENSE)**.
