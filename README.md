# Scene Traffic

[SA-TrafficEnhanced](https://www.nexusmods.com/gtasanandreas/mods/3115) follows the traffic that cutscenes and missions ask for.

An add-on for GTA San Andreas. It is part of [my custom GTA San Andreas mod set](https://github.com/Jorl17/gtasa-mods), the way in which I play the game. That repository lists all the parts.

## What you need

- GTA San Andreas **1.0 US** (`gta_sa.exe`). Other versions have other addresses, and Steam and Rockstar copies must be downgraded first.
- [Mod Loader](https://github.com/thelink2012/modloader) and an [ASI loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader).
- [SA-TrafficEnhanced](https://www.nexusmods.com/gtasanandreas/mods/3115) 1.0.8 by magentaturtle.

## Install

1. Install everything under "What you need".
2. Build the add-on, see "Build". There are no ready builds here yet.
3. Close the game and put the `.asi` file and the `.ini` file into a new folder in `modloader`, for example `modloader/Scene Traffic/`.
4. Start the game. The `.log` file next to the add-on says whether it works. To remove the add-on, delete the files again.

I install my own setup with [App Recipes](https://github.com/Jorl17/app-recipes), my personal tool that puts a whole modded game together from a recipe. You do not need it for this add-on.

## Details

Makes SA-TrafficEnhanced follow the traffic density that GTA San Andreas 1.0 US and its scripts ask for.

The game sets `CCarCtrl::CarDensityMultiplier` to 1 at start-up, to 0 for the whole length of every cutscene, and to
whatever a mission script asks for with `SET_CAR_DENSITY_MULTIPLIER`, often 0 during a scripted scene. SA-TrafficEnhanced
reads that value once as its base and then keeps writing its own density into the same variable. The game's 0 then
lasts a moment at most, and cars drove into cutscenes, for example through the taxi and police car of the opening
cutscene, which have no collision.

The add-on separates the two values:

- Every instruction in the game that writes the density, and the one where a cutscene saves it, uses a variable of the
  add-on instead: the density the game asks for.
- The traffic mod keeps writing its own density where it always has.
- In front of the car generator (`CCarCtrl::GenerateOneRandomCar`, which the traffic mod replaces with a jump to its
  own), the add-on creates no car while the game asks for 0, and otherwise multiplies the traffic mod's density by
  what the game asks for while the generator runs.

- SA-TrafficEnhanced also builds cars for two features outside that generator, a tow truck and a scripted event with
  a pair of cars. While the game asks for 0, the add-on returns from both at once; they are steps of the mod's state
  machines and start on a later frame.
- Its distant traffic is drawn by the mod itself, without collision, and swapped for real cars near the player. While
  the game asks for 0 that swap cannot happen, so the add-on also skips that drawing, and no stand-in drives through a
  cutscene. The original game has no distant traffic at all.
- The traffic mod also makes the distance at which the game removes a random car larger, so cars that the original game
  removes when a scene starts stayed and drove into it. While the game asks for 0, the add-on runs that removal with
  the distances of the original game.

It never removes a car. Without the traffic mod the game behaves as the original game.

`AppRecipes.SceneTraffic.log` records each change of the density the game asks for and each start and end of a
cutscene, with the traffic mod's density, the number of random cars and how many cars were not created.

Build with llvm-mingw:

    i686-w64-mingw32-clang -O2 -Wall -Wextra -Werror -shared -s -static scene_traffic.c -o AppRecipes.SceneTraffic.asi

PORTING.md lists the addresses and how to check them.

## Addresses

What we read, call or change in `gta_sa.exe` 1.0 US, with the names from the source:

| Address | Name | |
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

## Settings

`AppRecipes.SceneTraffic.ini` has the settings, each with an explanation.

Tests: `test_scene_traffic.c`. The comment at the top of each one says how to run it.

## Licence

GNU General Public License, version 3, see [LICENSE](LICENSE). GTA San Andreas belongs to Rockstar Games, and the other mods to their authors. This project has no connection to them.
