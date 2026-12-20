# AppRecipes.SceneTraffic.asi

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
