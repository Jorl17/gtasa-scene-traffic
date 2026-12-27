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
 * Places and hours. The traffic mod has many cars at every hour, also in the desert at night. While its generator runs, we multiply
 * the density by a share between 0 and 1 for the kind of area and the hour (share_of). The hours are the tables that Proper Ped
 * Density has for people, so streets with few people have few cars. When the share is very small, as in the country at night, one car
 * comes every few minutes. We also let the game choose no bicycles and tractors at night. We do not touch the distant traffic.
 *
 * CPopulation::AddToPopulation (0x614846) also reads the density; it sees the traffic mod's value, as without us.
 * PORTING.md lists the addresses and how to check them. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "plugin_log.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* GTA SA 1.0 US. */
#ifndef TRAFFIC_TEST /* the test has variables of its own for these */
#define CAR_DENSITY_MULTIPLIER 0x8A5B20u      /* CCarCtrl::CarDensityMultiplier (float) */
#define NUM_RANDOM_CARS 0x969094u             /* CCarCtrl::NumRandomCars (int32) */
#define NUM_MISSION_CARS 0x96909Cu            /* CCarCtrl::NumMissionCars (int32), the traffic mod counts them as traffic */
#define CAMERA_PLACE 0xB6F9CCu                /* the position of the camera (three floats) */
#define ZONE_TYPE 0xC0BC6Cu                   /* CPopCycle::m_nCurrentZoneType (int32), the order of popcycle.dat */
#define GAME_HOUR 0xB70153u                   /* CClock::ms_nGameClockHours (uint8) */
#define GAME_MINUTE 0xB70152u                 /* CClock::ms_nGameClockMinutes (uint8) */
#define GAME_DAY 0xB7014Eu                    /* CClock::CurrentDay (uint8), 1 is Sunday */
#endif
#define GENERATE_RANDOM_CARS 0x4341C0u        /* CCarCtrl::GenerateRandomCars, cdecl, called once per frame */
#define GENERATE_ONE_RANDOM_CAR 0x430050u     /* CCarCtrl::GenerateOneRandomCar, cdecl */
#define CUTSCENE_RUNNING 0xB5F851u            /* CCutsceneMgr::ms_running (bool) */
#define POSSIBLY_REMOVE_VEHICLE 0x424F80u     /* CCarCtrl::PossiblyRemoveVehicle(CVehicle*), cdecl */

#define CHOOSE_MODEL 0x424CE0u                /* CCarCtrl::ChooseModel(int32 *car_group), cdecl: a model or -1 */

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
    {0x2BBD0, {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8}, 6, 6, "car generator", NULL}, /* it calls this one directly, several times in a frame */
};
#define MOD_FUNCTION_COUNT ((int)(sizeof g_mod_functions / sizeof g_mod_functions[0]))

static volatile float g_game_density = 1.0f; /* the density the game and its scripts ask for */
static void (*g_generate_random_cars)(void);
static void (*g_one_random_car)(void);        /* the traffic mod's generator, or the game's */
static void (*g_possibly_remove_vehicle)(void *vehicle);
static int g_gate_tried;
static char g_log[MAX_PATH];

static void log_line(const char *format, ...) {
    va_list args;
    va_start(args, format);
    plugin_log_v(g_log, format, args);
    va_end(args);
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

/* ---- places and hours ---- */

enum Hours { BUSINESS, ENTERTAINMENT, NIGHTLIFE, RESIDENTIAL, SHOPPING, BEACH, PARK, AIRPORT, INDUSTRY, HOURS_COUNT };
static const char *const kHoursNames[HOURS_COUNT] = {"BUSINESS", "ENTERTAINMENT", "NIGHTLIFE", "RESIDENTIAL", "SHOPPING",
                                                     "BEACH", "PARK", "AIRPORT", "INDUSTRY"};
static float g_hours[2][HOURS_COUNT][24]; /* how many people are out, 0 to 1: a working day and the weekend */
static int g_have_hours;

/* The kinds of area in the order of popcycle.dat, with the hours they use, the share of the traffic by day, and the smallest share. */
typedef struct {
    enum Hours hours;
    float day, least;
} Area;
static const Area kAreas[] = {
    {BUSINESS, 1, .3f},       {RESIDENTIAL, .05f, 0},  {ENTERTAINMENT, 1, .3f}, {RESIDENTIAL, .07f, 0},  /* desert is 1, countryside 3 */
    {RESIDENTIAL, .8f, .2f},  {RESIDENTIAL, 1, .25f},  {RESIDENTIAL, 1, .25f},  {RESIDENTIAL, 1, .25f},  /* homes, gangland */
    {BEACH, 1, .2f},          {SHOPPING, 1, .25f},     {PARK, .8f, .15f},       {INDUSTRY, 1, .25f},
    {NIGHTLIFE, 1, .4f},      {SHOPPING, 1, .3f},      {SHOPPING, 1, .25f},     {RESIDENTIAL, .5f, .1f}, /* busy, busy, posh, rich and secluded */
    {AIRPORT, 1, .3f},        {PARK, .5f, .1f},        {INDUSTRY, .5f, 0},      {AIRPORT, .5f, .1f},     /* golf club, factory out of town, runway */
};
#define AREA_COUNT ((int)(sizeof kAreas / sizeof kAreas[0]))
#define COUNTRYSIDE 3
#define DESERT 1
#define RICH_HOMES 4
#define HOMES 5
#define FACTORY_IN_COUNTRY 18

/* The towns outside the three cities, as in data/info.zon. The game gives them the same kind of area as the open road, so they have a share of
 * their own. */
typedef struct { short west, south, east, north; } Rectangle_;
static const Rectangle_ kTowns[] = {
    {-2741, 2175, -2153, 2722}, /* Bayside */
    {-2325, -2584, -1964, -2212}, /* Angel Pine */
    {-1645, 2499, -1372, 2778}, /* El Quebrados */
    {-926, 1399, -719, 1635}, /* Las Barrancas */
    {-376, 826, 124, 1220}, /* Fort Carson */
    {2160, -149, 2577, 228}, /* Palomino Creek */
    {1120, 120, 1451, 493}, /* Montgomery */
    {1451, 347, 1582, 421}, /* Montgomery */
    {581, -675, 861, -405}, /* Dillimore */
    {105, -220, 350, 152}, /* Blueberry */
    {20, -404, 350, -220}, /* Blueberry */
};
/* The three cities, as in data/map.zon. */
static const Rectangle_ kCities[] = {{685, 476, 3000, 3000}, {-3000, -742, -1270, 1530}, {-1270, -402, -1038, 832}, {-1038, -146, -898, 377}, {480, -3000, 3000, -850}, {80, -2102, 1075, -1240}};
#define NEAR_CITY 200        /* metres around a city that still belong to it, unless the area is countryside or desert */
#define TOWN_DAY 0.11f       /* the share of the traffic by day in a town */
#define TOWN_LEAST 0.015f

#define FULL_FROM 0.6f       /* from this many people on, the area has all its cars */
#define QUIET 0.03f          /* below this share, single cars pass */
#define QUIET_LEAST_MS 90000 /* the time between two single cars */
#define QUIET_MORE_MS 180000
#define DAY_FROM 6      /* people use bicycles and tractors from this hour */
#define DAY_UNTIL 21    /* until this one */
#define CHOICES 12           /* how often we let the game choose again instead of one of those */

/* From Friday 20:00 to Sunday 20:00. Day 1 is Sunday. */
static int is_weekend(int day, int hour) {
    return day == 7 || (day == 6 && hour >= 20) || (day == 1 && hour < 20);
}

static int is_in(const Rectangle_ *list, int count, float x, float y, float margin) {
    for (int i = 0; i < count; i++)
        if (x > list[i].west - margin && x < list[i].east + margin && y > list[i].south - margin && y < list[i].north + margin) return 1;
    return 0;
}

/* Many places outside the cities have the kind of area of a city home, because it is the one of every place that the game does not set: the
 * airstrip in the desert, lakes, bridges and tunnels. Bayside has it too, and factories in the country have a kind of their own. So the place
 * on the map decides first. */
enum Where { OPEN_LAND, TOWN, CITY };
static enum Where where_is(int area, float x, float y) {
    if (is_in(kTowns, (int)(sizeof kTowns / sizeof *kTowns), x, y, 0)) return TOWN;
    if (area == COUNTRYSIDE || area == DESERT) return OPEN_LAND;
    int cities = (int)(sizeof kCities / sizeof *kCities);
    if (area == FACTORY_IN_COUNTRY) return is_in(kCities, cities, x, y, 0) ? CITY : OPEN_LAND;
    if (area == HOMES || area == RICH_HOMES) return is_in(kCities, cities, x, y, NEAR_CITY) ? CITY : OPEN_LAND;
    return CITY;
}

/* The share of the traffic for a kind of area at this time. The values change evenly within the hour. */
static float share_of(int area, enum Where where, int day, int hour, int minute) {
    if (!g_have_hours || area < 0 || area >= AREA_COUNT || hour < 0 || hour > 23) return 1;
    const Area *a = &kAreas[where == CITY || area == DESERT ? area : COUNTRYSIDE];
    const float *hours = g_hours[is_weekend(day, hour)][a->hours];
    float people = hours[hour] + (hours[(hour + 1) % 24] - hours[hour]) * (float)minute / 60;
    float share = (where == TOWN ? TOWN_DAY : a->day) * (people < FULL_FROM ? people / FULL_FROM : 1), least = where == TOWN ? TOWN_LEAST : a->least;
    return share < least ? least : share;
}

static float share_now(void) {
    const float *camera = (const float *)CAMERA_PLACE;
    int area = *(volatile int32_t *)ZONE_TYPE;
    return share_of(area, where_is(area, camera[0], camera[1]), *(volatile uint8_t *)GAME_DAY, *(volatile uint8_t *)GAME_HOUR, *(volatile uint8_t *)GAME_MINUTE);
}

/* Read the tables of Proper Ped Density. Return whether all are there. */
static int read_hours(const char *ini) {
    for (int weekend = 0; weekend < 2; weekend++) {
        for (int i = 0; i < HOURS_COUNT; i++) {
            char key[40], line[400], *at = line;
            snprintf(key, sizeof key, "Hours%s_%s", weekend ? "Weekend" : "", kHoursNames[i]);
            GetPrivateProfileStringA("proper_ped_density", key, "", line, sizeof line, ini);
            for (int hour = 0; hour < 24; hour++) {
                char *end;
                float value = strtof(at, &end);
                if (end == at || !(value >= 0 && value <= 1)) return 0;
                g_hours[weekend][i][hour] = value;
                at = end + (*end == ',');
            }
        }
    }
    return 1;
}

/* Whether a single car may come now, when the roads are almost empty. */
static int single_car_may_come(DWORD now, int cars, DWORD *next) {
    if (cars > 0) return 0;
    if (!*next) *next = now + QUIET_LEAST_MS + (DWORD)rand() % QUIET_MORE_MS;
    return (int32_t)(now - *next) >= 0;
}

static int (*g_choose_model)(int *group);

/* Bicycles, tractors and combine harvesters. */
static int only_by_day(int model) { return model == 481 || model == 509 || model == 510 || model == 531 || model == 532; }

static int choose_model_hook(int *group) {
    int model = g_choose_model(group), hour = *(volatile uint8_t *)GAME_HOUR;
    if (hour >= DAY_FROM && hour < DAY_UNTIL) return model;
    for (int i = 0; i < CHOICES && only_by_day(model); i++) model = g_choose_model(group);
    return only_by_day(model) ? -1 : model;
}

/* Run a car generator only while the game asks for traffic, at the traffic mod's density times the game's and the share of the place. */
static void run_generator(void (*generator)(void)) {
    static DWORD next_single;
    static int inside; /* the generator of the game can go on to the one of the traffic mod */
    if (inside) {
        generator();
        return;
    }
    float game = g_game_density;
    if (game <= 0.0f) {
        return;
    }
    volatile int32_t *cars = (volatile int32_t *)NUM_RANDOM_CARS, *mission_cars = (volatile int32_t *)NUM_MISSION_CARS;
    float share = share_now();
    if (share < QUIET) {
        if (!single_car_may_come(GetTickCount(), *cars, &next_single)) return;
        share = QUIET;
    } else {
        next_single = 0;
    }
    game *= share;
    /* The traffic mod counts the cars of scripts as traffic, also those far away. With a small share they would be all of it. */
    int before = *cars, scripted = share < 1 ? *mission_cars : 0;
    *mission_cars -= scripted;
    volatile float *density = (volatile float *)CAR_DENSITY_MULTIPLIER;
    float mod = *density;
    *density = mod * game;
    inside = 1;
    generator();
    inside = 0;
    *density = mod;
    *mission_cars += scripted;
    if (*cars > before) next_single = 0;
}

static void generate_one_random_car_gate(void) { run_generator(g_one_random_car); }

static void mod_function_gate(int index) {
    if (g_game_density <= 0.0f || (index != 2 && share_now() < QUIET)) { /* 2 only draws the distant traffic */
        return;
    }
    g_mod_functions[index].original();
}
static void tow_truck_gate(void) { mod_function_gate(0); }
static void pair_event_gate(void) { mod_function_gate(1); }
static void distant_traffic_gate(void) { mod_function_gate(2); }
static void mod_generator_gate(void) { run_generator(g_mod_functions[3].original); }
static void (*const kModFunctionGates[])(void) = {tow_truck_gate, pair_event_gate, distant_traffic_gate, mod_generator_gate};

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

/* sub esp, 8; fld [0xC0BC30]: the first instructions of ChooseModel. */
static const unsigned char kChooseModelStart[] = {0x83, 0xEC, 0x08, 0xD9, 0x05, 0x30, 0xBC, 0xC0, 0x00};

static void install_model_choice(void) {
    unsigned char *target = (unsigned char *)CHOOSE_MODEL;
    if (memcmp(target, kChooseModelStart, sizeof kChooseModelStart) != 0) {
        log_line("CCarCtrl::ChooseModel starts with bytes we do not know: bicycles at every hour.");
        return;
    }
    unsigned char *tramp = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return;
    memcpy(tramp, target, sizeof kChooseModelStart);
    tramp[sizeof kChooseModelStart] = 0xE9;
    *(int *)(tramp + sizeof kChooseModelStart + 1) = (int)((target + sizeof kChooseModelStart) - (tramp + sizeof kChooseModelStart + 5));
    g_choose_model = (int (*)(int *))(void *)tramp;
    unsigned char jump[5] = {0xE9};
    *(int *)(jump + 1) = (int)((unsigned char *)(void *)choose_model_hook - (target + 5));
    if (write_code(target, jump, sizeof jump)) log_line("No bicycles and tractors from %d:00 to %d:00.", DAY_UNTIL, DAY_FROM);
}

/* Once per frame: install the gate on the first frame, after the traffic mod has set up its own hook. */
static void generate_random_cars_hook(void) {
    if (!g_gate_tried) {
        g_gate_tried = 1;
        install_gate();
        install_mod_function_gates();
        install_removal_gate();
        if (g_have_hours) install_model_choice();
    }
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
    if (GetPrivateProfileIntA("SceneTraffic", "PlacesAndHours", 1, ini)) {
        char hours[MAX_PATH * 2];
        snprintf(hours, sizeof hours, "%s..\\proper_ped_density\\proper_ped_density.ini", path);
        g_have_hours = read_hours(hours);
        log_line(g_have_hours ? "The traffic depends on the place and the hour." : "The tables of Proper Ped Density are not there: as many cars at every hour.");
    }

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

#ifndef TRAFFIC_TEST
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        install(self);
    }
    return TRUE;
}
#endif
