#pragma once
// Is the player in flight? The area light rests while they are (its 25 lights only chase the ground far below) and
// comes back once they have landed. Fed with keen::ecs::LocomotionState each frame; no game code here, so
// tests/flight_tests.cpp runs it offline.
#include <cstdint>

namespace flight {

// keen::ecs::LocomotionState values, read by name from the game (layout_table.cpp).
struct States {
    unsigned falling = 0, flying = 0, gliding = 0;
};

constexpr uint64_t kLongFallMs = 3000; // a fall this long counts as flight; a triple jump on the flat (2.1 s, measured) does not
constexpr uint64_t kSettleMs = 300;    // this long out of the air before it counts as landed: a bounce does not flicker it
constexpr uint64_t kGapMs = 2000;      // no player for this long (loading, a teleport): start over, on the ground

struct Gate {
    bool inFlight = false;
    uint64_t last = 0, fallSince = 0, landedSince = 0;

    bool Update(unsigned state, const States& names, uint64_t now)
    {
        if (last && now - last > kGapMs) *this = {};
        last = now;
        if (state == names.gliding || state == names.flying) {
            inFlight = true;
            fallSince = landedSince = 0;
        } else if (state == names.falling) {
            // the glider folded, or a jump: as before, until the fall gets long
            landedSince = 0;
            if (!fallSince) fallSince = now;
            if (now - fallSince >= kLongFallMs) inFlight = true;
        } else {
            // walking, climbing, swimming, on the grappling hook, building flight at a base: light the ground again
            fallSince = 0;
            if (!landedSince) landedSince = now;
            if (now - landedSince >= kSettleMs) inFlight = false;
        }
        return inFlight;
    }
};

} // namespace flight
