/* AppRecipes.SceneTraffic.asi: makes SA-TrafficEnhanced follow the traffic density the game asks for, in GTA San
 * Andreas 1.0 US.
 *
 * The game and its scripts set CCarCtrl::CarDensityMultiplier: 1 at start-up, 0 for the whole length of a cutscene,
 * and whatever a mission script asks for with SET_CAR_DENSITY_MULTIPLIER, often 0 during a scripted scene. The game's
 * car generator, CCarCtrl::GenerateOneRandomCar, multiplies the traffic by it. SA-TrafficEnhanced reads that value once
 * as its base and then keeps writing its own density (preset factor x base x time of day) into the same variable, so
 * the game's 0 lasts a moment at most, and cars drove into cutscenes and through the taxi and police car of the opening
 * cutscene, which have no collision.
 *
 * We separate the two. Every instruction in the game that writes the density, and the one where a cutscene saves it
 * before setting 0, now uses our variable g_game_density instead: the density the game asks for. The traffic mod
 * keeps writing its value where it always has. In front of the car generator (the traffic mod replaces it with a jump
 * to its own) we create no car while the game asks for 0, and otherwise multiply the traffic mod's value by what the
 * game asks for while its generator runs. Without the traffic mod, the variable keeps the 1.0 the exe starts with, so
 * the game's generator sees exactly the density the game asked for, as in the original game.
 *
 * SA-TrafficEnhanced also builds cars of its own for two features, a tow truck and a scripted event with a pair of
 * cars, outside the car generator. Both are steps of its state machines that try again on the next frame when they
 * return without doing anything, so while the game asks for 0 we return from them at once, and they start later.
 * Its distant traffic is not made of game vehicles: it draws the models itself (RpAtomicRender) beyond the real
 * traffic, without collision, and swaps them for real cars near the player. While the game asks for 0 that swap
 * cannot happen, so we also skip that drawing, and no stand-in drives through a cutscene; the original game has no
 * distant traffic at all.
 *
 * The game removes a random car that is too far away in CCarCtrl::PossiblyRemoveVehicle, and the traffic mod makes
 * those distances larger. So cars that the original game removes when a scene starts stayed, and drove into the
 * scene. While the game asks for 0 we run that function with the distances of the original game.
 *
 * CPopulation::AddToPopulation (0x614846) also reads the density; it sees the traffic mod's value, as without us.
 * PORTING.md lists the addresses and how to check them. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* GTA SA 1.0 US. */
#define CAR_DENSITY_MULTIPLIER 0x8A5B20u      /* CCarCtrl::CarDensityMultiplier (float) */
#define GENERATE_RANDOM_CARS 0x4341C0u        /* CCarCtrl::GenerateRandomCars, cdecl, called once per frame */
#define GENERATE_ONE_RANDOM_CAR 0x430050u     /* CCarCtrl::GenerateOneRandomCar, cdecl */
#define CUTSCENE_RUNNING 0xB5F851u            /* CCutsceneMgr::ms_running (bool) */
#define NUM_RANDOM_CARS 0x969094u             /* CCarCtrl::NumRandomCars (int32) */
#define POSSIBLY_REMOVE_VEHICLE 0x424F80u     /* CCarCtrl::PossiblyRemoveVehicle(CVehicle*), cdecl */

/* The removal distances in PossiblyRemoveVehicle that the traffic mod changes, with the values in the exe: the
 * operands of "mov dword [esp+0x34], 45.0" and "mov dword [esp+0x34], 70.0", and a scale factor in .rdata. */
typedef struct {
    uintptr_t at;
    float original;
} RemovalDistance;
static const RemovalDistance kRemovalDistances[] = {
    {0x4250E2, 45.0f},
    {0x42510F, 70.0f},
    {0x858F94, 1.0f / 170.0f},
};
#define REMOVAL_DISTANCE_COUNT ((int)(sizeof kRemovalDistances / sizeof kRemovalDistances[0]))
/* sub esp, 0x2C; push esi; mov esi, [esp+0x34]: the first instructions of PossiblyRemoveVehicle. */
static const unsigned char kPossiblyRemoveStart[] = {0x83, 0xEC, 0x2C, 0x56, 0x8B, 0x74, 0x24, 0x34};

/* The instructions that use the density as the game's own value: the opcode bytes before the address operand. */
typedef struct {
    uintptr_t at;
    unsigned char opcode[2];
    int opcode_size;
    const char *what;
} DensityAccess;
static const DensityAccess kAccesses[] = {
    {0x4212E5, {0xC7, 0x05}, 2, "CCarCtrl::Init sets 1"},
    {0x4213E0, {0xC7, 0x05}, 2, "CCarCtrl::ReInit sets 1"},
    {0x4685CD, {0xC7, 0x05}, 2, "script code sets 1"},
    {0x47DDCA, {0x89, 0x0D}, 2, "SET_CAR_DENSITY_MULTIPLIER"},
    {0x5AFBDE, {0xC7, 0x05}, 2, "a cutscene sets 0"},
    {0x5AFD8F, {0x89, 0x0D}, 2, "a cutscene puts back the saved value"},
    {0x5B0664, {0xA1, 0x00}, 1, "a cutscene saves the value"},
};
#define ACCESS_COUNT ((int)(sizeof kAccesses / sizeof kAccesses[0]))

/* mov al, [0xB5F851]; test al, al; je +8: the first instructions of GenerateRandomCars. */
static const unsigned char kGenerateRandomCarsStart[] = {0xA0, 0x51, 0xF8, 0xB5, 0x00, 0x84, 0xC0, 0x74, 0x08};
/* In the 1.0 US exe GenerateOneRandomCar starts with "nop; jmp 0x403AEE". */
static const unsigned char kOneRandomCarStart[] = {0x90, 0xE9};

/* SA-TrafficEnhanced 1.0.8 functions that we skip while the game asks for traffic density 0, as offsets from its image
 * base, with their first bytes. All take no arguments. The tow truck's sixth to ninth bytes are an absolute address
 * that moves with the base, so we compare only its first five. */
typedef struct {
    uint32_t rva;
    unsigned char start[6];
    int compared; /* bytes of start to compare */
    int stolen;   /* whole instructions copied to the trampoline */
    const char *what;
    void (*original)(void);
} ModFunction;
static ModFunction g_mod_functions[] = {
    {0x45840, {0x55, 0x8B, 0xEC, 0x8B, 0x0D, 0x00}, 5, 9, "tow truck", NULL},
    {0x120A0, {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8}, 6, 6, "event with a pair of cars", NULL},
    {0x297F0, {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8}, 6, 6, "distant traffic drawing", NULL},
};
#define MOD_FUNCTION_COUNT ((int)(sizeof g_mod_functions / sizeof g_mod_functions[0]))

static volatile float g_game_density = 1.0f; /* the density the game and its scripts ask for */
static void (*g_generate_random_cars)(void);
static void (*g_one_random_car)(void);        /* the traffic mod's generator, or the game's */
static void (*g_possibly_remove_vehicle)(void *vehicle);
static int g_gate_tried;
static float g_logged_density = 1.0f;
static int g_logged_cutscene;
static int g_blocked;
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

static int write_code(unsigned char *at, const void *bytes, size_t size) {
    DWORD old;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(at, bytes, size);
    VirtualProtect(at, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    return 1;
}

/* Point every game access to the density at g_game_density, or none if any differs from what we expect. */
static int redirect_density_accesses(void) {
    for (int i = 0; i < ACCESS_COUNT; i++) {
        const unsigned char *at = (const unsigned char *)kAccesses[i].at;
        uint32_t operand;
        memcpy(&operand, at + kAccesses[i].opcode_size, 4);
        if (memcmp(at, kAccesses[i].opcode, (size_t)kAccesses[i].opcode_size) != 0 ||
            operand != CAR_DENSITY_MULTIPLIER) {
            log_line("The density access at %p (%s) is not what we know: off.", (void *)kAccesses[i].at,
                     kAccesses[i].what);
            return 0;
        }
    }
    uint32_t ours = (uint32_t)(uintptr_t)&g_game_density;
    for (int i = 0; i < ACCESS_COUNT; i++)
        write_code((unsigned char *)kAccesses[i].at + kAccesses[i].opcode_size, &ours, 4);
    return 1;
}

/* Create a car only while the game asks for traffic, at the traffic mod's density times the game's. */
static void generate_one_random_car_gate(void) {
    float game = g_game_density;
    if (game <= 0.0f) {
        g_blocked++;
        return;
    }
    volatile float *density = (volatile float *)CAR_DENSITY_MULTIPLIER;
    float mod = *density;
    *density = mod * game;
    g_one_random_car();
    *density = mod;
}

static void mod_function_gate(int index) {
    if (g_game_density <= 0.0f) {
        g_blocked++;
        return;
    }
    g_mod_functions[index].original();
}
static void tow_truck_gate(void) { mod_function_gate(0); }
static void pair_event_gate(void) { mod_function_gate(1); }
static void distant_traffic_gate(void) { mod_function_gate(2); }
static void (*const kModFunctionGates[])(void) = {tow_truck_gate, pair_event_gate, distant_traffic_gate};

/* While the game asks for no traffic, remove random cars at the distances of the original game. */
static void possibly_remove_vehicle_gate(void *vehicle) {
    if (g_game_density > 0.0f) {
        g_possibly_remove_vehicle(vehicle);
        return;
    }
    float mod[REMOVAL_DISTANCE_COUNT];
    for (int i = 0; i < REMOVAL_DISTANCE_COUNT; i++) {
        volatile float *value = (volatile float *)kRemovalDistances[i].at;
        mod[i] = *value;
        *value = kRemovalDistances[i].original;
    }
    g_possibly_remove_vehicle(vehicle);
    for (int i = 0; i < REMOVAL_DISTANCE_COUNT; i++) *(volatile float *)kRemovalDistances[i].at = mod[i];
}

static void install_removal_gate(void) {
    unsigned char *target = (unsigned char *)POSSIBLY_REMOVE_VEHICLE;
    if (memcmp(target, kPossiblyRemoveStart, sizeof kPossiblyRemoveStart) != 0) {
        log_line("CCarCtrl::PossiblyRemoveVehicle starts with bytes we do not know: no gate.");
        return;
    }
    /* The gate writes these values on every call, so we make them writable once here. */
    for (int i = 0; i < REMOVAL_DISTANCE_COUNT; i++) {
        DWORD old;
        if (!VirtualProtect((void *)kRemovalDistances[i].at, 4, PAGE_EXECUTE_READWRITE, &old)) return;
    }
    unsigned char *tramp = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return;
    memcpy(tramp, target, sizeof kPossiblyRemoveStart);
    tramp[sizeof kPossiblyRemoveStart] = 0xE9;
    *(int *)(tramp + sizeof kPossiblyRemoveStart + 1) =
        (int)((target + sizeof kPossiblyRemoveStart) - (tramp + sizeof kPossiblyRemoveStart + 5));
    g_possibly_remove_vehicle = (void (*)(void *))(void *)tramp;
    unsigned char jump[5] = {0xE9};
    *(int *)(jump + 1) = (int)((unsigned char *)(void *)possibly_remove_vehicle_gate - (target + 5));
    if (write_code(target, jump, sizeof jump)) log_line("Gate in front of CCarCtrl::PossiblyRemoveVehicle.");
}

/* Gate those functions of the traffic mod, if its plugin is loaded and its code is the version we know. */
static void install_mod_function_gates(void) {
    unsigned char *mod = (unsigned char *)GetModuleHandleA("SATrafficEnhanced.asi");
    if (!mod) return;
    for (int i = 0; i < MOD_FUNCTION_COUNT; i++) {
        unsigned char *target = mod + g_mod_functions[i].rva;
        if (memcmp(target, g_mod_functions[i].start, (size_t)g_mod_functions[i].compared) != 0) {
            log_line("SA-TrafficEnhanced's %s at +0x%X is not the code we know: not gated.", g_mod_functions[i].what,
                     g_mod_functions[i].rva);
            continue;
        }
        unsigned char *tramp = VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!tramp) continue;
        memcpy(tramp, target, (size_t)g_mod_functions[i].stolen);
        tramp[g_mod_functions[i].stolen] = 0xE9;
        *(int *)(tramp + g_mod_functions[i].stolen + 1) =
            (int)((target + g_mod_functions[i].stolen) - (tramp + g_mod_functions[i].stolen + 5));
        g_mod_functions[i].original = (void (*)(void))(void *)tramp;
        unsigned char jump[5] = {0xE9};
        *(int *)(jump + 1) = (int)((unsigned char *)(void *)kModFunctionGates[i] - (target + 5));
        if (write_code(target, jump, sizeof jump)) log_line("Gate in front of SA-TrafficEnhanced's %s.", g_mod_functions[i].what);
    }
}

/* Put the gate at the start of GenerateOneRandomCar, in front of whatever jump is there. */
static void install_gate(void) {
    unsigned char *target = (unsigned char *)GENERATE_ONE_RANDOM_CAR;
    unsigned char *next;
    if (target[0] == 0xE9) { /* the traffic mod's jump to its own generator */
        next = target + 5 + *(int *)(target + 1);
    } else if (memcmp(target, kOneRandomCarStart, sizeof kOneRandomCarStart) == 0) {
        next = target + 6 + *(int *)(target + 2);
    } else {
        log_line("CCarCtrl::GenerateOneRandomCar starts with bytes we do not know: no gate.");
        return;
    }
    unsigned char *tramp = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return;
    tramp[0] = 0xE9;
    *(int *)(tramp + 1) = (int)(next - (tramp + 5));
    g_one_random_car = (void (*)(void))(void *)tramp;
    unsigned char jump[5] = {0xE9};
    *(int *)(jump + 1) = (int)((unsigned char *)(void *)generate_one_random_car_gate - (target + 5));
    if (write_code(target, jump, sizeof jump))
        log_line("Gate in front of CCarCtrl::GenerateOneRandomCar, which goes on to %p.", (void *)next);
}

/* Once per frame: install the gate on the first frame, after the traffic mod has set up its own hook, and log. */
static void generate_random_cars_hook(void) {
    if (!g_gate_tried) {
        g_gate_tried = 1;
        install_gate();
        install_mod_function_gates();
        install_removal_gate();
    }
#if 0 /* A line whenever the density or the cutscene state changes, with the number of cars. Turned off. */
    float game = g_game_density;
    int cutscene = *(volatile unsigned char *)CUTSCENE_RUNNING != 0;
    if (game != g_logged_density || cutscene != g_logged_cutscene) {
        log_line("%s; the game asks for traffic density %.2f, the traffic mod writes %.2f. Random cars: %d; %d not "
                 "created since the last line.",
                 cutscene ? "Cutscene" : "No cutscene", game, *(volatile float *)CAR_DENSITY_MULTIPLIER,
                 *(volatile int *)NUM_RANDOM_CARS, g_blocked);
        g_logged_density = game;
        g_logged_cutscene = cutscene;
        g_blocked = 0;
    }
#endif
    g_generate_random_cars();
}

static void install(HINSTANCE self) {
    char path[MAX_PATH], ini[MAX_PATH];
    DWORD n = GetModuleFileNameA(self, path, MAX_PATH);
    while (n > 0 && path[n - 1] != '\\') n--;
    path[n] = 0;
    snprintf(g_log, sizeof g_log, "%sAppRecipes.SceneTraffic.log", path);
    snprintf(ini, sizeof ini, "%sAppRecipes.SceneTraffic.ini", path);
    if (!GetPrivateProfileIntA("SceneTraffic", "Enabled", 1, ini)) return;

    unsigned char *target = (unsigned char *)GENERATE_RANDOM_CARS;
    if (memcmp(target, kGenerateRandomCarsStart, sizeof kGenerateRandomCarsStart) != 0) {
        log_line("CCarCtrl::GenerateRandomCars is not the GTA SA 1.0 US code we know, or another mod hooks it: off.");
        return;
    }
    if (!redirect_density_accesses()) return;
    /* The first instruction, mov al, [0xB5F851], has no relative address, so it runs as it is in the trampoline. */
    unsigned char *tramp = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return;
    memcpy(tramp, target, 5);
    tramp[5] = 0xE9;
    *(int *)(tramp + 6) = (int)((target + 5) - (tramp + 10));
    g_generate_random_cars = (void (*)(void))(void *)tramp;
    unsigned char jump[5] = {0xE9};
    *(int *)(jump + 1) = (int)((unsigned char *)(void *)generate_random_cars_hook - (target + 5));
    if (write_code(target, jump, sizeof jump)) log_line("On: the traffic mod follows the density the game asks for.");
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        install(self);
    }
    return TRUE;
}
