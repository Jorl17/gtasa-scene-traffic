/* AppRecipes.SceneTraffic.asi: fewer new cars during missions and scripted scenes in GTA San Andreas 1.0 US.
 *
 * SA-TrafficEnhanced doubles the traffic. Cars driven by mission scripts often have no collision, so in scripted
 * scenes, such as the drive in the opening scene, other traffic passes through them, and with double traffic that
 * happens often. We never remove a car. We only stop the game from adding random cars:
 *
 * - while a mission runs, once there are MissionMaxCars random cars or more;
 * - during a scene with the widescreen bars, once there are SceneMaxCars or more, and we skip the burst of up to 100
 *   cars that the game makes right after a cutscene;
 * - whenever a script lowers the game's traffic density (CCarCtrl::CarDensityMultiplier, often 0 during scenes), once
 *   there are MissionMaxCars times that density or more, so at 0 we add none.
 *
 * The original game sets the traffic density to 0 for the whole length of a cutscene (CCutsceneMgr::
 * LoadCutsceneData_postload), so nothing adds random cars then. SA-TrafficEnhanced replaces the game's generator,
 * CCarCtrl::GenerateOneRandomCar, with a jump at its start, and in the opening cutscene a car drove through the taxi
 * and police car, which have no collision. We put a check in front of that jump on the first frame, after the mod has
 * installed it: while a cutscene runs or the density is 0, no random car is created, as in the original game.
 *
 * Outside missions and scenes, traffic is as the traffic mod makes it.
 *
 * We hook the start of CCarCtrl::GenerateRandomCars, which the game calls once per frame, and check its first bytes
 * before patching. Addresses are from the gta-reversed project; PORTING.md says how to check them. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* GTA SA 1.0 US. */
#define GENERATE_RANDOM_CARS 0x4341C0u        /* CCarCtrl::GenerateRandomCars, cdecl, no arguments */
#define CUTSCENE_RUNNING 0xB5F851u            /* CCutsceneMgr::ms_running (bool) */
#define WIDESCREEN_ON (0xB6F028u + 0x3Du)     /* TheCamera.m_bWideScreenOn (bool) */
#define NUM_RANDOM_CARS 0x969094u             /* CCarCtrl::NumRandomCars (int32) */
#define COUNTDOWN_TO_CARS_AT_START 0x9690C0u  /* CCarCtrl::CountDownToCarsAtStart (int8) */
#define ON_A_MISSION_FLAG 0xA476ACu           /* CTheScripts::OnAMissionFlag: offset of $ONMISSION in ScriptSpace */
#define SCRIPT_SPACE 0xA49960u                /* CTheScripts::ScriptSpace */
#define CAR_DENSITY_MULTIPLIER 0x8A5B20u      /* CCarCtrl::CarDensityMultiplier (float), set by scripts */
#define GENERATE_ONE_RANDOM_CAR 0x430050u     /* CCarCtrl::GenerateOneRandomCar, cdecl, no arguments */
/* In the 1.0 US exe the function starts with "nop; jmp 0x403AEE". */
static const unsigned char kOneRandomCarStart[] = {0x90, 0xE9};

/* mov al, [0xB5F851]; test al, al; je +8; mov byte [0x9690C0], 2; ret */
static const unsigned char kExpected[] = {0xA0, 0x51, 0xF8, 0xB5, 0x00, 0x84, 0xC0, 0x74, 0x08,
                                          0xC6, 0x05, 0xC0, 0x90, 0x96, 0x00, 0x02, 0xC3};
#define STOLEN 5 /* the mov al, [0xB5F851] */

typedef enum { STATE_FREE, STATE_MISSION, STATE_SCENE, STATE_CUTSCENE } State;
static const char *const kStateNames[] = {"free roam", "mission", "scene with widescreen bars", "cutscene"};

static void (*g_original)(void);
static void (*g_one_random_car)(void); /* the traffic mod's generator, or the game's */
static int g_gate_tried;
static int g_blocked;                  /* random cars not created since the last log line */
static int g_mission_max_cars = 18;
static int g_scene_max_cars = 15;
static State g_state = STATE_FREE;
static float g_density = 1.0f;
static char g_log[MAX_PATH];

static void log_line(const char *format, ...) {
    FILE *f = fopen(g_log, "a");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    va_list args;
    va_start(args, format);
    vfprintf(f, format, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

/* As CTheScripts::IsPlayerOnAMission. */
static int on_a_mission(void) {
    int offset = *(volatile int *)ON_A_MISSION_FLAG;
    return offset && *(volatile int *)(SCRIPT_SPACE + (unsigned)offset) == 1;
}

/* Create a random car unless a cutscene runs or the script traffic density is 0, as in the original game. */
static void generate_one_random_car_gate(void) {
    if (*(volatile unsigned char *)CUTSCENE_RUNNING || *(volatile float *)CAR_DENSITY_MULTIPLIER <= 0.0f) {
        g_blocked++;
        return;
    }
    g_one_random_car();
}

/* Put our gate at the start of GenerateOneRandomCar, in front of whatever jump is there. */
static void install_gate(void) {
    unsigned char *target = (unsigned char *)GENERATE_ONE_RANDOM_CAR;
    unsigned char *next;
    if (target[0] == 0xE9) { /* a jump to the traffic mod's generator */
        next = target + 5 + *(int *)(target + 1);
    } else if (memcmp(target, kOneRandomCarStart, sizeof kOneRandomCarStart) == 0) {
        next = target + 6 + *(int *)(target + 2);
    } else {
        log_line("CCarCtrl::GenerateOneRandomCar starts with bytes we do not know: no gate during cutscenes.");
        return;
    }
    unsigned char *tramp = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return;
    tramp[0] = 0xE9;
    *(int *)(tramp + 1) = (int)(next - (tramp + 5));
    g_one_random_car = (void (*)(void))(void *)tramp;
    DWORD old;
    if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    target[0] = 0xE9;
    *(int *)(target + 1) = (int)((unsigned char *)(void *)generate_one_random_car_gate - (target + 5));
    VirtualProtect(target, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, 5);
    log_line("Gate in front of CCarCtrl::GenerateOneRandomCar, which goes on to %p.", (void *)next);
}

static void generate_random_cars_hook(void) {
    if (!g_gate_tried) {
        g_gate_tried = 1;
        install_gate();
    }
    int cars = *(volatile int *)NUM_RANDOM_CARS;
    int mission = on_a_mission();
    State state = *(volatile unsigned char *)CUTSCENE_RUNNING ? STATE_CUTSCENE
                  : *(volatile unsigned char *)WIDESCREEN_ON  ? STATE_SCENE
                  : mission                                   ? STATE_MISSION
                                                              : STATE_FREE;
    float density = *(volatile float *)CAR_DENSITY_MULTIPLIER;
    if (state != g_state || density != g_density)
    {
        log_line("Now %s%s, script traffic density %.2f. Random cars: %d; %d not created since the last line.",
                 kStateNames[state], mission && state != STATE_MISSION ? " (on a mission)" : "", density, cars,
                 g_blocked);
        g_blocked = 0;
    }
    g_state = state;
    g_density = density;
    /* During a cutscene the game itself returns at once and adds no cars. */
    if (state == STATE_CUTSCENE) {
        g_original();
        return;
    }
    if (state == STATE_SCENE) *(volatile signed char *)COUNTDOWN_TO_CARS_AT_START = 0;
    int limit = state == STATE_SCENE ? g_scene_max_cars : state == STATE_MISSION ? g_mission_max_cars : -1;
    if (density < 1.0f) {
        int scripted = (int)((float)g_mission_max_cars * (density > 0.0f ? density : 0.0f));
        if (limit < 0 || scripted < limit) limit = scripted;
    }
    if (limit >= 0 && cars >= limit) return;
    /* With the countdown at 1, the game now tries to add up to 100 cars at once. */
    int burst = *(volatile signed char *)COUNTDOWN_TO_CARS_AT_START == 1;
    g_original();
    if (burst)
        log_line("The game's burst after loading or a cutscene added %d random cars (now %d).",
                 *(volatile int *)NUM_RANDOM_CARS - cars, *(volatile int *)NUM_RANDOM_CARS);
}

static void install(HINSTANCE self) {
    char path[MAX_PATH], ini[MAX_PATH];
    DWORD n = GetModuleFileNameA(self, path, MAX_PATH);
    while (n > 0 && path[n - 1] != '\\') n--;
    path[n] = 0;
    snprintf(g_log, sizeof g_log, "%sAppRecipes.SceneTraffic.log", path);
    snprintf(ini, sizeof ini, "%sAppRecipes.SceneTraffic.ini", path);
    if (!GetPrivateProfileIntA("SceneTraffic", "Enabled", 1, ini)) return;
    g_mission_max_cars = (int)GetPrivateProfileIntA("SceneTraffic", "MissionMaxCars", 18, ini);
    g_scene_max_cars = (int)GetPrivateProfileIntA("SceneTraffic", "SceneMaxCars", 15, ini);

    unsigned char *target = (unsigned char *)GENERATE_RANDOM_CARS;
    if (memcmp(target, kExpected, sizeof kExpected) != 0) {
        log_line("CCarCtrl::GenerateRandomCars is not the GTA SA 1.0 US code we know, or another mod hooks it: off.");
        return;
    }
    unsigned char *tramp = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return;
    memcpy(tramp, target, STOLEN);
    tramp[STOLEN] = 0xE9;
    *(int *)(tramp + STOLEN + 1) = (int)((target + STOLEN) - (tramp + STOLEN + 5));
    g_original = (void (*)(void))(void *)tramp;
    DWORD old;
    if (!VirtualProtect(target, STOLEN, PAGE_EXECUTE_READWRITE, &old)) return;
    target[0] = 0xE9;
    *(int *)(target + 1) = (int)((unsigned char *)(void *)generate_random_cars_hook - (target + 5));
    VirtualProtect(target, STOLEN, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, STOLEN);
    log_line("On: MissionMaxCars %d, SceneMaxCars %d.", g_mission_max_cars, g_scene_max_cars);
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        install(self);
    }
    return TRUE;
}
