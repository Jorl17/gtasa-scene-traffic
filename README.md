# Scene Traffic

Keeps the cars of [SA-TrafficEnhanced](https://www.nexusmods.com/gtasanandreas/mods/3115) out of cutscenes and mission scenes that should have no traffic. It also gives each place and hour a fitting number of cars: few in the countryside, almost none there at night, and no bicycles or tractors at night.

This is one part of [my custom GTA San Andreas mod set](https://github.com/Jorl17/gtasa-mods), the way in which I play the game.

## What you need

- GTA San Andreas **1.0 US** (`gta_sa.exe`). If you have the Steam or the Rockstar version, downgrade it to 1.0 US first.
- [Mod Loader](https://github.com/thelink2012/modloader) and an [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader).
- [SA-TrafficEnhanced](https://www.nexusmods.com/gtasanandreas/mods/3115) 1.0.8 by magentaturtle.
- Optional: [Proper Ped Density](https://www.patreon.com/jessica_natalia/posts/proper-ped-179264324) 0.2, for the number of cars by place and hour. We read its tables from `modloader/proper_ped_density/proper_ped_density.ini`, so its folder must have this name and be next to ours. Without it, there are as many cars at every hour.
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), to build the add-on. There is no finished file to download yet.

## Install

1. Install everything under "What you need".
2. Download this repository and build the add-on, see [Build and tests](#build-and-tests). You get the file `AppRecipes.SceneTraffic.asi`.
3. Close the game. Make a new folder in `modloader`, for example `modloader/Scene Traffic`, and copy `AppRecipes.SceneTraffic.asi` and `AppRecipes.SceneTraffic.ini` into it.
4. Start the game and load a save. Then open `AppRecipes.SceneTraffic.log`, which is in the same folder. The line `On: the traffic mod follows the density the game asks for.` means that the add-on works.

To remove the add-on, delete that folder.

I normally install my whole game with [App Recipes](https://github.com/Jorl17/app-recipes), my personal installer. You do not need it here.

## Settings

The settings are in `AppRecipes.SceneTraffic.ini`:

- `Enabled`: 0 turns the add-on off.
- `PlacesAndHours`: 1 makes the traffic depend on the area and the hour. 0 leaves the number of cars to the traffic mod.

## How it works

**The problem.** The amount of traffic is one number, `CCarCtrl::CarDensityMultiplier`. The game sets it to 0 for every cutscene, and mission scripts set it with `SET_CAR_DENSITY_MULTIPLIER`, often to 0 for a scene. [SA-TrafficEnhanced](https://www.nexusmods.com/gtasanandreas/mods/3115) reads the number once and then writes its own density to the same place all the time, so the 0 of the game is lost. Cars then drive into cutscenes, for example through the taxi and the police car of the first one, which have no collision.

**Two numbers instead of one.** The seven instructions of the game that write or save the number now use a variable of ours. The traffic mod still uses the original place. Before a car is created, we look at our variable. When it is 0, we create no car. Otherwise we multiply the density of the traffic mod by it.

**Other cars of the traffic mod.** While the game asks for 0, we also do the following:

- We skip two features of the traffic mod that create cars in another way, a tow truck and an event with a pair of cars. They start later.
- We do not draw its distant traffic. These cars are only pictures without collision and could not become normal cars during a scene.
- We remove cars at the distances of the original game. The traffic mod makes these distances larger, so cars would stay and drive into the scene.

**Places and hours.** We multiply the density by a share for the kind of area and the hour, from the tables of [Proper Ped Density](https://www.patreon.com/jessica_natalia/posts/proper-ped-179264324), so streets with few people also have few cars. Towns outside the cities have a share of their own. When the share is very small, a single car comes every few minutes. From 21:00 to 6:00 we choose other vehicles instead of bicycles, tractors and combine harvesters. The distant traffic does not change with the hour.

The log contains each change of the density by the game, each cutscene and the number of cars. [PORTING.md](PORTING.md) lists the addresses and how to check them.

### Addresses in gta_sa.exe 1.0 US

We read, call or change these addresses:

| Address | Name in the source | What it is |
|---|---|---|
| `0x424CE0` | `CHOOSE_MODEL` | CCarCtrl::ChooseModel(int32 *car_group), cdecl: a model or -1 |
| `0x424F80` | `POSSIBLY_REMOVE_VEHICLE` | CCarCtrl::PossiblyRemoveVehicle(CVehicle*), cdecl |
| `0x430050` | `GENERATE_ONE_RANDOM_CAR` | CCarCtrl::GenerateOneRandomCar, cdecl |
| `0x4341C0` | `GENERATE_RANDOM_CARS` | CCarCtrl::GenerateRandomCars, cdecl, called once per frame |
| `0x8A5B20` | `CAR_DENSITY_MULTIPLIER` | CCarCtrl::CarDensityMultiplier (float) |
| `0x969094` | `NUM_RANDOM_CARS` | CCarCtrl::NumRandomCars (int32) |
| `0x96909C` | `NUM_MISSION_CARS` | CCarCtrl::NumMissionCars (int32), the traffic mod counts them as traffic |
| `0xB5F851` | `CUTSCENE_RUNNING` | CCutsceneMgr::ms_running (bool) |
| `0xB6F9CC` | `CAMERA_PLACE` | the position of the camera (three floats) |
| `0xB7014E` | `GAME_DAY` | CClock::CurrentDay (uint8), 1 is Sunday |
| `0xB70152` | `GAME_MINUTE` | CClock::ms_nGameClockMinutes (uint8) |
| `0xB70153` | `GAME_HOUR` | CClock::ms_nGameClockHours (uint8) |
| `0xC0BC6C` | `ZONE_TYPE` | CPopCycle::m_nCurrentZoneType (int32), the order of popcycle.dat |

### Offsets in SATrafficEnhanced.asi 1.0.8

The offsets count from the start of the loaded file:

| Address | Name in the source | What it is |
|---|---|---|
| `0x120A0` | `g_mod_functions` | the event with a pair of cars |
| `0x297F0` | `g_mod_functions` | draws the distant traffic |
| `0x2BBD0` | `g_mod_functions` | creates cars |
| `0x45840` | `g_mod_functions` | the tow truck |

## Build and tests

Put the `bin` folder of [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) in `PATH` and run this in a shell such as [Git Bash](https://git-scm.com/downloads):

    sh build.sh

`build.sh` builds only the add-on.

The test checks the number of cars for places and hours. It needs the settings file of your own [Proper Ped Density](https://www.patreon.com/jessica_natalia/posts/proper-ped-179264324):

    i686-w64-mingw32-clang -O1 -static -o test_scene_traffic.exe test_scene_traffic.c
    test_scene_traffic.exe <proper_ped_density.ini>

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA San Andreas belongs to Rockstar Games, and the other mods belong to their authors. This project has no connection to them.
