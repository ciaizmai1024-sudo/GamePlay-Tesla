#include "../src/gameview/gameplay_park.h"
#include <cstdio>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed: %s\n", #x); return 1; } } while (0)

int main() {
    using namespace gameplay;
    ParkGate gate;
    CHECK(gate.update(GearSample::Park, LiveFlag::On, LiveFlag::Missing, MotionSample::Stopped));
    CHECK(!gate.update(GearSample::Park, LiveFlag::On, LiveFlag::On, MotionSample::Moving));
    for (int i = 0; i < 8; ++i) {
        CHECK(!gate.update(GearSample::Other, LiveFlag::Off, LiveFlag::On, MotionSample::Stopped));
        CHECK(!gate.update(GearSample::Unreadable, LiveFlag::Off, LiveFlag::On, MotionSample::Stopped));
        CHECK(!gate.update(GearSample::Missing, LiveFlag::Missing, LiveFlag::On, MotionSample::Stopped));
        CHECK(!gate.update(GearSample::Missing, LiveFlag::Off, LiveFlag::Missing, MotionSample::Missing));
        CHECK(!gate.update(GearSample::Missing, LiveFlag::Off, LiveFlag::On, MotionSample::Moving));
    }
    const auto accessory = [&] { return gate.update(GearSample::Missing, LiveFlag::Off,
                                                     LiveFlag::On, MotionSample::Missing); };
    for (int i = 0; i < 4; ++i) CHECK(!accessory());
    CHECK(accessory());
    CHECK(accessory());
    CHECK(!gate.update(GearSample::Missing, LiveFlag::On, LiveFlag::On, MotionSample::Missing));
    for (int i = 0; i < 4; ++i) CHECK(!accessory());
    CHECK(accessory());
    CHECK(!gate.update(GearSample::Missing, LiveFlag::Off, LiveFlag::Off, MotionSample::Missing));
    CHECK(!accessory());
    return 0;
}
