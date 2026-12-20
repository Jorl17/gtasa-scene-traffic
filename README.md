# AppRecipes.SceneTraffic.asi

Calm traffic during cutscenes and scripted scenes in GTA San Andreas 1.0 US, for use with SA-TrafficEnhanced.

SA-TrafficEnhanced draws distant traffic as cars without collision and swaps them for real traffic near the player.
The game creates no traffic while a cutscene runs, so those stand-ins stay, and the cars of a cutscene drive through
them, for example the police car in the opening cutscene.

- During a cutscene or a scene with the widescreen bars, the add-on hides every random car without collision and shows
  it again when the scene ends. It deletes nothing.
- During a scene with the widescreen bars that is not a cutscene, the game creates random cars only while there are
  fewer than `SceneMaxCars`, and the burst of up to 100 cars after a cutscene is skipped.

Settings are in `AppRecipes.SceneTraffic.ini` next to the add-on. The add-on writes `AppRecipes.SceneTraffic.log`:
when each scene starts and ends, how many cars it hid, and how often a hidden car was visible again during the scene
(which would mean another mod shows it again every frame).

Build with llvm-mingw:

    i686-w64-mingw32-clang -O2 -Wall -Wextra -Werror -shared -s -static scene_traffic.c -o AppRecipes.SceneTraffic.asi

PORTING.md lists the addresses and how to check them.
