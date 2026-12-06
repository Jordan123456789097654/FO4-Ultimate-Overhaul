<h1 align="center">FO4 Ultimate Overhaul</h1>

<div align="center">
  <a href="https://github.com/Jordan123456789097654/FO4-Ultimate-Overhaul/releases/latest"><img src="https://img.shields.io/github/v/release/Jordan123456789097654/FO4-Ultimate-Overhaul?style=flat&color=2ecc71" alt="latest release" /></a>
  <img src="https://img.shields.io/github/issues/Jordan123456789097654/FO4-Ultimate-Overhaul?style=flat&color=orange" alt="issues" />
  <img src="https://img.shields.io/github/stars/Jordan123456789097654/FO4-Ultimate-Overhaul?style=flat&color=orange" alt="stars" />
</div>

---

**FO4 Ultimate Overhaul** is an all-in-one F4SE plugin and in-game **F5 Hub** for **Fallout 4**, built to overhaul combat, gore, squads, faction territory, settlements, and sandbox tools in a single modern overlay.<br><br>
Featuring a **Viewer Discretion Advised** startup warning, a **12-tab DirectX 11 ImGui Hub** (`F5`), and a standalone **Dark-Mode Installer & Launcher**, everything is configurable both pre-launch and live in-game.<br><br>

<div align="center">
  <a href="https://github.com/Jordan123456789097654/FO4-Ultimate-Overhaul/releases/latest">Latest Release</a> |
  <a href="https://github.com/Jordan123456789097654/FO4-Ultimate-Overhaul/releases/latest/download/FO4UltimateOverhaul-Installer.exe">Download Installer</a> |
  <a href="https://github.com/Jordan123456789097654/FO4-Ultimate-Overhaul/issues">Issues</a>
</div>

## Features & Hub Tabs (`F5`)

- **Player & Cheats:** God Mode, Infinite Carry Weight, NoClip (`tcl`), Free Camera (`tfc`), Full Heal & Cure Rads, Clear Bounties, Speed & Jump sliders, Time Speed & Weather Control, Skip Cutscene, and Unlock Map Markers.
- **Character:** S.P.E.C.I.A.L. sliders (`1–100`), Set Level, Add XP, Perk Points, Infinite Ammo, One-Hit Kill, No Fall Damage, Always Stealth Boy, and Quick Perks.
- **Gore & AI:** `Vanilla`, `Brutal`, and `Extreme` gore presets, boosted dismemberment & decapitation, extra blood splatter & decals, Bloody Mess, NPC bleed-out, AI difficulty modes, and Headshot multiplier.
- **Squad Commander:** Recruit up to 10 friendly/neutral NPCs, toggle Essential/Invincible, spawn mercenary allies, and issue Follow / Hold / Attack / Supply / Dismiss orders.
- **Wasteland Syndicate:** Custom Syndicate name & faction style, rank progression, 15 claimable settlements, daily Caps & Chems tribute, rival faction raids (`1–15` wave size), and Black Market Contracts.
- **Spawner & Loadouts:** Spawn 12 enemy/creature types, 7 companions, battlefield tools (`Kill All`, `Resurrect`, `Pacify`, `Unlock`), and 1-click gear loadouts.
- **Settlements & Economy:** Unlimited Settlement Build Budget, 0 Fusion Core Drain, `1x–10x` Economy Multiplier, and instant building shipments.
- **Items, Power Armor & Fast Travel:** Searchable item spawner, Legendary weapon mods, full Power Armor sets on frames (`T-45`, `T-51`, `T-60`, `X-01`, `Raider`) with Jetpack/materials, and 22+ Commonwealth fast-travel locations.
- **Quick Hotkeys (Menu Closed):** `F5` (Hub) | `F6` (Full Heal) | `F7` (God Mode) | `F8` (Skip Cutscene).

## Installation

1. Make sure **Fallout 4** and **F4SE** (`f4se_loader.exe`) are installed.
2. Download and run [`FO4UltimateOverhaul-Installer.exe`](https://github.com/Jordan123456789097654/FO4-Ultimate-Overhaul/releases/latest/download/FO4UltimateOverhaul-Installer.exe).
3. Pick your presets/modules, click **Install / Update Mod**, and launch with **Launch Fallout 4 (F4SE)**.

## Development

### Dependencies

- `CMake` (`3.20+`) and `llvm-mingw` (or Visual Studio C++ Build Tools)
- `.NET 8 SDK` (for building the Windows Forms Installer/Launcher)

### Building

- Clone the repository:
  ```sh
  git clone https://github.com/Jordan123456789097654/FO4-Ultimate-Overhaul
  ```
- Build the F4SE plugin (`FO4UltimateOverhaul.dll`):
  ```powershell
  cd plugin
  cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
  cmake --build build -j 8
  ```
- Build the Installer (`FO4UltimateOverhaul-Installer.exe`):
  ```powershell
  cd installer
  dotnet publish FO4UltimateOverhaul.Installer.csproj -c Release -o ..\dist
  ```
