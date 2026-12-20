# AppRecipes.SceneTraffic.asi

Fewer new cars during missions and scripted scenes in GTA San Andreas 1.0 US, for use with SA-TrafficEnhanced.

SA-TrafficEnhanced doubles the traffic. Cars driven by mission scripts often have no collision, so in scripted scenes,
such as the drive in the opening scene, other traffic passes through them, and with double traffic that happens often.

The add-on never removes a car. It only stops the game from adding random cars:

- while a mission runs, once there are `MissionMaxCars` random cars or more (18, about the game's own amount);
- during a scene with the widescreen bars, once there are `SceneMaxCars` or more (15), and it skips the burst of up to
  100 cars the game makes right after a cutscene;
- whenever a script lowers the game's traffic density (`CCarCtrl::CarDensityMultiplier`, often 0 during scenes), once
  there are `MissionMaxCars` times that density or more, so at 0 it adds none;
- while a cutscene runs or that density is 0, no random car at all, as in the original game, which sets the density to
  0 for every cutscene. For this the add-on puts a check in front of SA-TrafficEnhanced's own car generator, which
  replaces `CCarCtrl::GenerateOneRandomCar` (`0x430050`), on the first frame after the mod has installed it.

Outside missions and scenes, traffic is as the traffic mod makes it.

Settings are in `AppRecipes.SceneTraffic.ini` next to the add-on. The add-on writes `AppRecipes.SceneTraffic.log` with
every change between free roam, mission and scene and every change of the script traffic density, with the number of
random cars at that moment.

Build with llvm-mingw:

    i686-w64-mingw32-clang -O2 -Wall -Wextra -Werror -shared -s -static scene_traffic.c -o AppRecipes.SceneTraffic.asi

PORTING.md lists the addresses and how to check them.
