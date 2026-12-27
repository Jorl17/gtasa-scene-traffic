# Addresses and how to check them

Everything is in `gta_sa.exe` 1.0 US. Names come from the gta-reversed project
(https://github.com/gta-reversed/gta-reversed): `RH_ScopedInstall` lines give function addresses and `StaticRef` lines
give variables. Check each by disassembling the exe (`llvm-objdump -d gta_sa.exe`).

## The density and every game access to it

`CCarCtrl::CarDensityMultiplier` is the float at `0x8A5B20` (1.0 in the exe's data). To find every access, search the
disassembly for `0x8a5b20`. In 1.0 US there are these, and the add-on points the first seven at its own variable:

| Address | Instruction | What |
|---|---|---|
| `0x4212E5` | `C7 05 <addr> 00 00 80 3F` | `CCarCtrl::Init` sets 1 |
| `0x4213E0` | `C7 05 <addr> 00 00 80 3F` | `CCarCtrl::ReInit` sets 1 |
| `0x4685CD` | `C7 05 <addr> 00 00 80 3F` | script code sets 1 |
| `0x47DDCA` | `89 0D <addr>` | the script command SET_CAR_DENSITY_MULTIPLIER |
| `0x5AFBDE` | `C7 05 <addr> 00 00 00 00` | `CCutsceneMgr::LoadCutsceneData_postload` sets 0 |
| `0x5AFD8F` | `89 0D <addr>` | `CCutsceneMgr::DeleteCutsceneData` puts back the saved value |
| `0x5B0664` | `A1 <addr>` | a cutscene saves the value before it starts |
| `0x4300E9` | `A1 <addr>` | `CCarCtrl::GenerateOneRandomCar` reads it (left alone) |
| `0x614846` | `D8 0D <addr>` | `CPopulation::AddToPopulation` reads it (left alone) |

The add-on checks the opcode bytes and the address operand of all seven before it changes any.

## The hooks

| What | Address | How to check |
|---|---|---|
| `CCarCtrl::GenerateRandomCars` | `0x4341C0` | First bytes `A0 51 F8 B5 00 84 C0 74 08` (it reads `CCutsceneMgr::ms_running` at `0xB5F851`). Called once per frame; the add-on hooks it to install the gate on the first frame. |
| `CCarCtrl::GenerateOneRandomCar` | `0x430050` | In the exe it starts with `90 E9` (`nop; jmp 0x403AEE`). [SA-TrafficEnhanced](https://www.nexusmods.com/gtasanandreas/mods/3115) 1.0.8 checks 6 bytes there and writes a jump to its own generator, which reads the density through a pointer to `0x8A5B20`. The add-on follows whichever jump is there. |
| `CCarCtrl::NumRandomCars` | `0x969094` | Only for the log. |

## SA-TrafficEnhanced 1.0.8

In its plugin, a table at `0x1009ED24` holds the pointer to the density. It reads the density once into its base
(`0x10033B95`) and writes `preset factor x base x time of day factor` into it (`0x100356F8`). Its generator at
`0x1002BBD0` reads it (`0x1002BC53`). It patches GenerateRandomCars only from `0x434222` on, so the start of that
function stays free.

It also builds cars outside its generator: a tow truck in the function at offset `0x45840` (model 525, first bytes
`55 8B EC 8B 0D` and an absolute address) and an event with a pair of cars at offset `0x120A0` (first bytes
`55 8B EC 83 E4 F8`), both called from its state machines (`0x46120` and `0x3B8C0`), which call them again on a later
frame if they do nothing. The plugin loads at a different base each time (`DYNAMIC_BASE`), so the add-on finds it with
`GetModuleHandle` and adds the offsets. Ghidra (`analyzeHeadless` with a script that decompiles the functions holding
its calls to `CWorld::Add`, `0x563220`) shows all four places where it adds cars: these two, its generator, and one
more inside the event.

Its distant traffic is drawn at offset `0x297F0` (first bytes `55 8B EC 83 E4 F8`, no arguments), the only place that
calls `RpAtomicRender` (`0x7491C0`); a stub at `0x363C0` calls it and then jumps on into the game's drawing. These
cars are not in the game's vehicle pool, which is why they have no collision.

`CCarCtrl::PossiblyRemoveVehicle` (`0x424F80`, cdecl, first bytes `83 EC 2C 56 8B 74 24 34`) computes the removal
distance from the immediate 45.0 at `0x4250E2`, the immediate 70.0 at `0x42510F` and the factor 1/170 at `0x858F94`.
[SA-TrafficEnhanced](https://www.nexusmods.com/gtasanandreas/mods/3115) reads all three as its base values (around offset `0x33BA9`) and writes larger ones. It calls the
function through its own wrapper, not by patching its start.

Its frame function calls the generator `0x2BBD0` directly from `0x34F22`, `0x34FA0` and `0x35020`, up to 8 times in a frame, and not
through `0x430050`. So the gate has to be at the start of `0x2BBD0`. A rule for the number of cars has to cover all four places above.
