# HoldMyMead

A lightweight, zero-ESP SKSE64 plugin for Skyrim SE/AE/VR that stops followers, summons, and nearby bystanders from turning tavern brawls and sparring duels into massacres.

## Why HoldMyMead?

In modded Skyrim load orders — especially with large follower frameworks or AI-aware companion mods — brawls and scripted sparring matches often spiral out of control:

- Vanilla handles brawls via quest factions (`DGIntimidateFaction`, `CompanionsSingleCombatFaction`, `MQBladesSparringFaction`, `MQSovngardeSparringFaction`), which don't stop third-party followers, summons, or bystanders from treating a punch-up as hostile combat.
- If a follower joins in, the brawl immediately cancels into real lethal combat or triggers town-wide aggro.

HoldMyMead enforces "everybody else, hold my mead" cleanly at the C++ engine level without touching scripts, quests, or records.

## How It Works

1. **Brawl & Sparring Detection**
   - Monitors `DGIntimidateQuest` (stages `10–14`), `CompanionsSingleCombatQuest`, and `MQSkyHavenSparring` via SKSE quest/combat event sinks, plus active combat involving Skyrim's brawl/sparring factions (`DGIntimidateFaction`, `CompanionsSingleCombatFaction`, `MQBladesSparringFaction`, `MQSovngardeSparringFaction`).
2. **Engine-Level Target & Damage Isolation**
   - Hooks `RE::Character::CheckValidTarget`, `UpdateCombat`, and `HandleHealthDamage`.
   - Prevents non-player third parties (followers, conjured summons, bystanders) from acquiring or keeping the brawl opponent as a valid target — and vice versa — and nullifies stray non-player damage between interlopers and the brawl opponent.
   - If a genuine hostile enemy ambushes the party mid-brawl (`HasNonBrawlCombatTarget`), interlopers are **not** stripped of combat against real enemies.
3. **Clean Release**
   - Automatically disengages when the quest stage advances/stops or when the brawl opponent leaves combat, sweeping any lingering third-party aggro.

## Compatibility

- **Zero ESP / Zero Papyrus:** Safe to install or uninstall at any point mid-playthrough; writes nothing into save files.
- **Follower Frameworks & Custom Companions:** Works alongside NFF, standalone voiced followers, summons, and town NPCs without patches.
- **Modern Brawl Bug Fix:** Fully compatible.
- **Runtime Support:** Multi-targeted with CommonLibSSE-NG (Address Library).
  - **Verified in-game:** Skyrim AE `1.6.1170` (Steam).
  - **SE / GOG / VR:** Built and targeted via CommonLibSSE-NG; community verification welcome.

## Requirements

- [SKSE64](https://skse.silverlock.org/) (for your Skyrim version)
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)

## Installation

1. Install `HoldMyMead-v1.0.0.zip` through **Mod Organizer 2** or **Vortex** (it places `HoldMyMead.dll` inside `SKSE/Plugins/`).
2. *(Optional)* Install `HoldMyMead-v1.0.0-pdb.zip` if you want symbol names in CrashLogger logs.
3. Check `Documents\My Games\Skyrim Special Edition\SKSE\HoldMyMead.log` (or the `Skyrim VR` / `Skyrim Special Edition GOG` equivalent) to confirm loading and brawl guard events.

## Building from Source

Requires Visual Studio 2022+ (Desktop C++ x64), CMake 3.24+, Ninja, and vcpkg (`VCPKG_ROOT` set with `commonlibsse-ng` and `spdlog` dependencies).

```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## License

This project uses [CommonLibSSE-NG](https://github.com/CharmedBaryon/CommonLibSSE-NG) and is licensed under the **GNU General Public License v3.0** (`GPL-3.0-or-later`). See [LICENSE](LICENSE) for the full text.
