// cl /std:c++20 /EHsc /W4 tests\flight_tests.cpp && flight_tests.exe
#include "../src/flight.h"
#include <cstdio>

static int failed = 0;
#define CHECK(x) do { if (!(x)) { ++failed; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

int main()
{
    constexpr unsigned Walk = 0, Fall = 2, Fly = 3, Glide = 4, Climb = 7, Swim = 9, Build = 11;
    const flight::States n{Fall, Fly, Glide};
    uint64_t t = 1000;
    flight::Gate g;
    // runs state for ms at 60 Hz; the last answer
    auto run = [&](unsigned s, uint64_t ms) { bool r = false; for (uint64_t e = t + ms; t < e; t += 16) r = g.Update(s, n, t); return r; };

    CHECK(!run(Walk, 1000));
    CHECK(!run(Fall, 900));           // a jump
    CHECK(!run(Walk, 100));
    for (int i = 0; i < 5; ++i) { CHECK(!run(Fall, 800)); CHECK(!run(Walk, 32)); } // hopping never adds up
    CHECK(run(Glide, 16));            // at once
    CHECK(run(Fall, 200));            // glider folded: still in the air
    CHECK(run(Glide, 500));
    CHECK(run(Walk, 100));            // touched down, not settled
    CHECK(run(Fall, 100));            // bounced
    CHECK(run(Walk, 250));            // the settling starts over
    CHECK(!run(Walk, 200));           // landed
    CHECK(run(Fly, 16));
    CHECK(!run(Swim, 400));           // landed in water
    CHECK(run(Glide, 16));
    CHECK(!run(Climb, 400));          // onto a wall
    CHECK(!run(Build, 5000));         // building flight keeps the light
    CHECK(!run(Fall, 2200));          // a triple jump on the flat
    CHECK(run(Fall, 1000));           // a long fall
    CHECK(!run(Walk, 400));
    CHECK(run(Glide, 100));
    t += 5000;                        // a loading screen while gliding
    CHECK(!run(Walk, 16));
    CHECK(!run(99, 1000));            // an unknown state lights the ground
    printf(failed ? "%d failed\n" : "flight: all passed\n", failed);
    return failed != 0;
}
