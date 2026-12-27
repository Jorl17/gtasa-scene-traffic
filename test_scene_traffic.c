/* Tests scene_traffic.c: test_scene_traffic <proper_ped_density.ini>. The variables of the game are ours here. */
#include <stdint.h>
#define TRAFFIC_TEST
static float test_density;
static int32_t test_cars, test_mission_cars, test_zone;
static float test_camera[3];
static uint8_t test_hour, test_minute, test_day;
#define CAR_DENSITY_MULTIPLIER ((uintptr_t)&test_density)
#define NUM_RANDOM_CARS ((uintptr_t)&test_cars)
#define NUM_MISSION_CARS ((uintptr_t)&test_mission_cars)
#define CAMERA_PLACE ((uintptr_t)test_camera)
#define ZONE_TYPE ((uintptr_t)&test_zone)
#define GAME_HOUR ((uintptr_t)&test_hour)
#define GAME_MINUTE ((uintptr_t)&test_minute)
#define GAME_DAY ((uintptr_t)&test_day)
#include "scene_traffic.c"
#include <math.h>

static int failed;
static void check(int ok, const char *what) { printf("%-6s %s\n", ok ? "ok" : "FAILED", what); failed += !ok; }

static float g_seen_density;
static int g_seen_mission, g_calls, g_choice;
static void fake_generator(void) {
    g_calls++;
    g_seen_density = *(volatile float *)CAR_DENSITY_MULTIPLIER;
    g_seen_mission = *(volatile int32_t *)NUM_MISSION_CARS;
    ++*(volatile int32_t *)NUM_RANDOM_CARS;
}
static int only_bicycles(int *group) { (void)group; return 510; }
static int bicycle_then_car(int *group) { (void)group; return g_choice++ ? 400 : 481; }

static void at(int zone, int day, int hour) {
    *(int32_t *)ZONE_TYPE = zone;
    *(uint8_t *)GAME_DAY = (uint8_t)day;
    *(uint8_t *)GAME_HOUR = (uint8_t)hour;
    *(uint8_t *)GAME_MINUTE = 0;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    check(share_of(1, OPEN_LAND, 2, 3, 0) == 1, "without the tables nothing changes");
    g_have_hours = read_hours(argv[1]);
    check(g_have_hours, "read the tables of Proper Ped Density");
    static const char *const kNames[] = {"business", "desert", "entertainment", "countryside", "rich homes", "homes", "poor homes", "gangland", "beach", "shopping",
        "park", "industry", "entertainment, busy", "shopping, busy", "shopping, posh", "rich, secluded", "airport", "golf club", "factory out of town", "runway"};
    int fits = 1;
    for (int area = 0; area < AREA_COUNT; area++) {
        printf("       %-20s", kNames[area]);
        for (int hour = 0; hour < 24; hour += 3) printf(" %02d:%3.0f%%", hour, 100 * share_of(area, area == 1 || area == 3 || area == 18 ? OPEN_LAND : CITY, 3, hour, 0));
        printf("\n");
        for (int day = 1; day < 8; day++) for (int m = 0; m < 1440; m++) { float s = share_of(area, area == 1 || area == 3 || area == 18 ? OPEN_LAND : CITY, day, m / 60, m % 60); fits &= s >= 0 && s <= 1; }
    }
    printf("       %-20s", "a town");
    for (int hour = 0; hour < 24; hour += 3) printf(" %02d:%3.0f%%", hour, 100 * share_of(3, TOWN, 3, hour, 0));
    printf("\n");
    check(fits, "every share is between 0 and 1");
/* The kinds of area are those of the running game. */
    static const struct { const char *name; int x, y, area; enum Where where; } kPlaces[] = {
        {"Dillimore", 707, -546, 3, TOWN},
        {"Angel Pine", -2130, -2370, 3, TOWN},
        {"Blueberry", 220, -150, 3, TOWN},
        {"Montgomery", 1300, 300, 3, TOWN},
        {"Palomino Creek", 2300, 20, 3, TOWN},
        {"Fort Carson", -150, 1100, 1, TOWN},
        {"El Quebrados", -1500, 2600, 1, TOWN},
        {"Las Barrancas", -800, 1500, 1, TOWN},
        {"Bayside", -2480, 2300, 5, TOWN},
        {"Bayside Marina", -2250, 2400, 4, TOWN},
        {"road by the farm", -95, -1146, 3, OPEN_LAND},
        {"Whetstone road", -1293, -1704, 3, OPEN_LAND},
        {"Verdant Meadows", 400, 2500, 5, OPEN_LAND},
        {"Restricted Area", 200, 1900, 5, OPEN_LAND},
        {"Fallen Tree", -600, -500, 18, OPEN_LAND},
        {"Octane Springs", 500, 1440, 18, OPEN_LAND},
        {"Hunter Quarry", 600, 870, 18, OPEN_LAND},
        {"Sherman Dam", -720, 2040, 18, OPEN_LAND},
        {"Tierra Robada", -1700, 2300, 1, OPEN_LAND},
        {"Fisher's Lagoon", 2025, -120, 5, OPEN_LAND},
        {"Mount Chiliad", -2300, -1700, 3, OPEN_LAND},
        {"Red County road", 900, -80, 3, OPEN_LAND},
        {"Ganton", 2450, -1680, 7, CITY},
        {"Mulholland", 1300, -650, 10, CITY},
        {"Richman", 370, -1100, 4, CITY},
        {"Rodeo", 400, -1400, 14, CITY},
        {"Santa Maria Beach", 350, -1900, 8, CITY},
        {"Doherty", -2030, -20, 5, CITY},
        {"Foster Valley", -2000, -900, 0, CITY},
        {"Easter Bay Airport", -1400, -200, 19, CITY},
        {"the Strip", 2057, 1283, 12, CITY},
        {"Redsands West", 1537, 2100, 5, CITY},
        {"Prickle Pine", 1600, 2700, 4, CITY},
    };
    for (int i = 0; i < (int)(sizeof kPlaces / sizeof *kPlaces); i++) {
        enum Where where = where_is(kPlaces[i].area, (float)kPlaces[i].x, (float)kPlaces[i].y);
        printf("       %-20s kind %2d  15:00 %3.0f%%  21:00 %3.0f%%  03:00 %3.0f%%\n", kPlaces[i].name, kPlaces[i].area, 100 * share_of(kPlaces[i].area, where, 3, 15, 0), 100 * share_of(kPlaces[i].area, where, 3, 21, 0), 100 * share_of(kPlaces[i].area, where, 3, 3, 0));
        check(where == kPlaces[i].where, kPlaces[i].name);
    }
    for (int hour = 0; hour < 24; hour++) fits &= share_of(3, TOWN, 3, hour, 0) > 1.4f * share_of(3, OPEN_LAND, 3, hour, 0);
    check(fits, "a town has clearly more cars than the open road at every hour");
    for (int hour = 0; hour < 5; hour++) fits &= share_of(1, OPEN_LAND, 3, hour, 0) < QUIET && share_of(3, OPEN_LAND, 3, hour, 0) < QUIET;
    check(fits, "desert and country are quiet from midnight to 5:00 on a working day");
    check(share_of(12, CITY, 3, 3, 0) >= .3f && share_of(0, CITY, 3, 12, 0) == 1, "the Strip is awake at night, and offices have all cars at noon");
    check(is_weekend(6, 20) && !is_weekend(6, 19) && is_weekend(1, 19) && !is_weekend(1, 20), "the weekend");

    g_one_random_car = fake_generator;
    volatile float *density = (volatile float *)CAR_DENSITY_MULTIPLIER;
    volatile int32_t *cars = (volatile int32_t *)NUM_RANDOM_CARS, *mission = (volatile int32_t *)NUM_MISSION_CARS;
    *density = 2; *mission = 11;
    at(0, 3, 12);
    generate_one_random_car_gate();
    check(g_calls == 1 && g_seen_density == 2 && g_seen_mission == 11, "in the city at noon the traffic mod decides");
    at(3, 3, 12);
    generate_one_random_car_gate();
    check(g_calls == 2 && fabsf(g_seen_density - .14f) < .001f && g_seen_mission == 0 && *density == 2 && *mission == 11, "seven in a hundred in the country, and the values are back");
    at(1, 3, 3);
    generate_one_random_car_gate();
    check(g_calls == 2, "no new car in the desert at night while others are there");
    *cars = 0;
    for (int i = 0; i < 1000; i++) generate_one_random_car_gate();
    check(g_calls == 2, "the road stays empty");
    DWORD next = 0, now = 5000;
    check(!single_car_may_come(now, 0, &next) && next - now >= QUIET_LEAST_MS && next - now < QUIET_LEAST_MS + QUIET_MORE_MS, "the next car comes in 1.5 to 4.5 minutes");
    check(single_car_may_come(next, 0, &next) && !single_car_may_come(next, 1, &next), "then one comes, and not a second");
    g_game_density = 0;
    at(0, 3, 12);
    generate_one_random_car_gate();
    check(g_calls == 2, "none in a cutscene");

    g_game_density = 1;
    g_mod_functions[3].original = fake_generator;
    int calls = g_calls;
    at(1, 3, 3);
    *cars = 5;
    for (int i = 0; i < 100; i++) mod_generator_gate();
    check(g_calls == calls, "the direct calls of the traffic mod bring no car at night either");
    g_mod_functions[0].original = g_mod_functions[1].original = g_mod_functions[2].original = fake_generator;
    tow_truck_gate();
    pair_event_gate();
    check(g_calls == calls, "no tow truck and no pair of cars at night in the country");
    distant_traffic_gate();
    check(g_calls == calls + 1, "the distant traffic stays");
    calls = g_calls;
    at(3, 3, 12);
    mod_generator_gate();
    check(g_calls == calls + 1 && fabsf(g_seen_density - .14f) < .001f, "by day they bring seven in a hundred");
    g_one_random_car = mod_generator_gate;
    generate_one_random_car_gate();
    check(g_calls == calls + 2 && fabsf(g_seen_density - .14f) < .001f, "one gate after the other counts once");
    at(3, 3, 12);

    int group;
    g_choose_model = only_bicycles;
    check(choose_model_hook(&group) == 510, "bicycles by day");
    at(3, 3, 3);
    check(choose_model_hook(&group) == -1, "none at night");
    g_choose_model = bicycle_then_car;
    check(choose_model_hook(&group) == 400, "a car comes instead");
    printf("%d failed\n", failed);
    return failed;
}
