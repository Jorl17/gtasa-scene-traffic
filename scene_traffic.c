/* AppRecipes.SceneTraffic.asi: calm traffic during cutscenes and scripted scenes in GTA San Andreas 1.0 US.
 *
 * SA-TrafficEnhanced draws distant traffic as cars without collision, which it swaps for real traffic near the player.
 * The game creates no traffic while a cutscene runs, so those stand-ins stay and the cars of a cutscene drive through
 * them. The mod does not read the cutscene flag, so we do the following.
 *
 * - During a cutscene or a scene with the widescreen bars, we hide every random car that has no collision, and show
 *   it again when the scene ends. Nothing is deleted, so the traffic mod keeps its own bookkeeping.
 * - During a scene with the widescreen bars (a scripted scene that is not a cutscene), we let the game create random
 *   cars only while there are fewer than SceneMaxCars of them, and we skip the burst of up to 100 cars the game makes
 *   right after a cutscene.
 *
 * We hook the start of CCarCtrl::GenerateRandomCars, which the game calls once per frame, and check its first bytes
 * before patching. Addresses and layouts are from the gta-reversed project; PORTING.md says how to check them. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stddef.h>

/* GTA SA 1.0 US. */
#define GENERATE_RANDOM_CARS 0x4341C0u        /* CCarCtrl::GenerateRandomCars, cdecl, no arguments */
#define CUTSCENE_RUNNING 0xB5F851u            /* CCutsceneMgr::ms_running (bool) */
#define WIDESCREEN_ON (0xB6F028u + 0x3Du)     /* TheCamera.m_bWideScreenOn (bool) */
#define NUM_RANDOM_CARS 0x969094u             /* CCarCtrl::NumRandomCars (int32) */
#define COUNTDOWN_TO_CARS_AT_START 0x9690C0u  /* CCarCtrl::CountDownToCarsAtStart (int8) */
#define VEHICLE_POOL 0xB74494u                /* CPools::ms_pVehiclePool */
#define VEHICLE_SIZE 0xA18u                   /* size of one vehicle pool slot */
#define ENTITY_FLAGS 0x1Cu                    /* CEntity::m_nFlags: bit 0 uses collision, bit 7 visible */
#define FLAG_USES_COLLISION 0x01u
#define FLAG_VISIBLE 0x80u
#define VEHICLE_CREATED_BY 0x4A4u             /* CVehicle::m_nCreatedBy: 1 = random */
#define CREATED_BY_RANDOM 1

/* mov al, [0xB5F851]; test al, al; je +8; mov byte [0x9690C0], 2; ret */
static const unsigned char kExpected[] = {0xA0, 0x51, 0xF8, 0xB5, 0x00, 0x84, 0xC0, 0x74, 0x08,
                                          0xC6, 0x05, 0xC0, 0x90, 0x96, 0x00, 0x02, 0xC3};
#define STOLEN 5 /* the mov al, [0xB5F851] */

typedef struct {
    unsigned char *objects;
    signed char *byte_map; /* high bit set: free slot */
    int size;
} Pool;

#define MAX_HIDDEN 1024
static void (*g_original)(void);
static unsigned char *g_hidden[MAX_HIDDEN];
static int g_hidden_count;
static int g_scene_max_cars = 15;
static int g_hide_ghost_cars = 1;
static int g_in_scene;
static int g_reshown; /* hidden cars we found visible again during the scene */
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

static int is_hidden(unsigned char *vehicle) {
    for (int i = 0; i < g_hidden_count; i++)
        if (g_hidden[i] == vehicle) return 1;
    return 0;
}

/* Hide the random cars without collision. Run once per frame during a scene. */
static void hide_ghost_cars(void) {
    const Pool *pool = *(Pool *const *)VEHICLE_POOL;
    if (!pool) return;
    for (int i = 0; i < pool->size; i++) {
        if (pool->byte_map[i] < 0) continue;
        unsigned char *vehicle = pool->objects + (size_t)i * VEHICLE_SIZE;
        uint32_t *flags = (uint32_t *)(vehicle + ENTITY_FLAGS);
        if (vehicle[VEHICLE_CREATED_BY] != CREATED_BY_RANDOM || (*flags & FLAG_USES_COLLISION)) continue;
        if (!(*flags & FLAG_VISIBLE)) continue;
        if (is_hidden(vehicle)) {
            g_reshown++;
        } else {
            if (g_hidden_count == MAX_HIDDEN) continue;
            g_hidden[g_hidden_count++] = vehicle;
        }
        *flags &= ~FLAG_VISIBLE;
    }
}

/* Show again the cars we hid that are still in the pool without collision. A slot can hold another car by now;
 * a car with collision is left as it is. */
static void show_ghost_cars(void) {
    const Pool *pool = *(Pool *const *)VEHICLE_POOL;
    int shown = 0;
    for (int h = 0; pool && h < g_hidden_count; h++) {
        unsigned char *vehicle = g_hidden[h];
        ptrdiff_t index = (vehicle - pool->objects) / (ptrdiff_t)VEHICLE_SIZE;
        if (index < 0 || index >= pool->size || pool->byte_map[index] < 0) continue;
        uint32_t *flags = (uint32_t *)(vehicle + ENTITY_FLAGS);
        if (vehicle[VEHICLE_CREATED_BY] != CREATED_BY_RANDOM || (*flags & FLAG_USES_COLLISION)) continue;
        *flags |= FLAG_VISIBLE;
        shown++;
    }
    log_line("Scene ended: hid %d cars without collision, showed %d again; %d times a hidden car was visible again "
             "during the scene. Random cars now: %d.",
             g_hidden_count, shown, g_reshown, *(volatile int *)NUM_RANDOM_CARS);
    g_hidden_count = 0;
    g_reshown = 0;
}

static void generate_random_cars_hook(void) {
    int cutscene = *(volatile unsigned char *)CUTSCENE_RUNNING != 0;
    int widescreen = *(volatile unsigned char *)WIDESCREEN_ON != 0;
    int scene = cutscene || widescreen;
    if (scene && !g_in_scene)
        log_line("Scene started (%s). Random cars: %d.", cutscene ? "cutscene" : "widescreen bars",
                 *(volatile int *)NUM_RANDOM_CARS);
    if (!scene && g_in_scene) show_ghost_cars();
    g_in_scene = scene;
    if (scene && g_hide_ghost_cars) hide_ghost_cars();
    if (scene && !cutscene) {
        *(volatile signed char *)COUNTDOWN_TO_CARS_AT_START = 0;
        if (*(volatile int *)NUM_RANDOM_CARS >= g_scene_max_cars) return;
    }
    g_original();
}

static void install(HINSTANCE self) {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(self, path, MAX_PATH);
    while (n > 0 && path[n - 1] != '\\') n--;
    path[n] = 0;
    char ini[MAX_PATH];
    snprintf(g_log, sizeof g_log, "%sAppRecipes.SceneTraffic.log", path);
    snprintf(ini, sizeof ini, "%sAppRecipes.SceneTraffic.ini", path);
    if (!GetPrivateProfileIntA("SceneTraffic", "Enabled", 1, ini)) return;
    g_scene_max_cars = (int)GetPrivateProfileIntA("SceneTraffic", "SceneMaxCars", 15, ini);
    g_hide_ghost_cars = (int)GetPrivateProfileIntA("SceneTraffic", "HideGhostCars", 1, ini);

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
    log_line("On: SceneMaxCars %d, HideGhostCars %d.", g_scene_max_cars, g_hide_ghost_cars);
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        install(self);
    }
    return TRUE;
}
