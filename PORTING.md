# Addresses and how to check them

Everything is in `gta_sa.exe` 1.0 US and comes from the gta-reversed project
(https://github.com/gta-reversed/gta-reversed): `RH_ScopedInstall` lines give function addresses and `StaticRef` lines
give variables. Check each by disassembling the exe (`llvm-objdump -d --start-address=... gta_sa.exe`).

| What | Address | How to check |
|---|---|---|
| `CCarCtrl::GenerateRandomCars` | `0x4341C0` | First bytes `A0 51 F8 B5 00 84 C0 74 08 C6 05 C0 90 96 00 02 C3`: it reads `ms_running`, and in a cutscene sets `CountDownToCarsAtStart` to 2 and returns. The add-on compares these bytes before patching. |
| `CCutsceneMgr::ms_running` | `0xB5F851` | The byte read by the first instruction above. |
| `TheCamera.m_bWideScreenOn` | `0xB6F028 + 0x3D` | `CCamera::SetWideScreenOn` at `0x50C140` is `mov byte [ecx+0x3D], 1`. |
| `CCarCtrl::NumRandomCars` | `0x969094` | Compared with 45 (`cmp eax, 0x2d`) at `0x43421D` in GenerateRandomCars. SA-TrafficEnhanced patches that 45. |
| `CCarCtrl::CountDownToCarsAtStart` | `0x9690C0` | Written in the first bytes above. |
| `CCarCtrl::CarDensityMultiplier` | `0x8A5B20` | `StaticRef<float>(0x8A5B20)` in `CarCtrl.h`; set to 1.0 in `CCarCtrl::Init`, and by the script command SET_CAR_DENSITY_MULTIPLIER. |
| `CTheScripts::OnAMissionFlag` | `0xA476AC` | The offset of the $ONMISSION variable in `CTheScripts::ScriptSpace` (`0xA49960`); on a mission when that variable is 1, as `CTheScripts::IsPlayerOnAMission`. |

SA-TrafficEnhanced 1.0.8 patches GenerateRandomCars only from `0x434222` on (the 45-car limit and one more byte) and
hooks `CCarCtrl::GenerateOneRandomCar` (`0x430050`), so the start of GenerateRandomCars stays free for this hook. If a
new version hooks the start too, the byte check fails, the add-on logs it and does nothing.
