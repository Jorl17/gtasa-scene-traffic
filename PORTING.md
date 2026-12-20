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
| `CPools::ms_pVehiclePool` | `0xB74494` | A pool is `{objects, byte map, size}`; a byte map entry with the high bit set is a free slot. A vehicle slot is `0xA18` bytes. |
| `CEntity::m_nFlags` | `+0x1C` | Bit 0 uses collision, bit 7 visible (`Entity.h` in gta-reversed; `CPlaceable` is 0x18 bytes, then `m_pRwObject`). |
| `CVehicle::m_nCreatedBy` | `+0x4A4` | `CVehicle::SetVehicleCreatedBy` at `0x6D5D70` reads `movzbl 0x4a4(%esi)`. 1 is a random car. |

SA-TrafficEnhanced 1.0.8 patches GenerateRandomCars only from `0x434222` on (the 45-car limit and one more byte) and
hooks `CCarCtrl::GenerateOneRandomCar` (`0x430050`), so the start of GenerateRandomCars stays free for this hook. If a
new version hooks the start too, the byte check fails, the add-on logs it and does nothing.
