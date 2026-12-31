#pragma once

namespace gameplay {

enum class GearSample { Missing, Park, Other, Unreadable };
enum class LiveFlag { Missing, Off, On };
enum class MotionSample { Missing, Stopped, Moving };

// Current gear wins whenever the vehicle provides it. In Accessory, QtCar
// intentionally invalidates it when the drive rail turns off. Never latch a
// historical gear; require independent valid rail and brake data at every tick.
class ParkGate {
public:
    bool update(GearSample gear, LiveFlag rail, LiveFlag brake, MotionSample motion) {
        if (gear != GearSample::Missing) {
            stable_ = 0;
            return gear == GearSample::Park && motion != MotionSample::Moving;
        }
        if (rail != LiveFlag::Off || brake != LiveFlag::On || motion == MotionSample::Moving) {
            stable_ = 0;
            return false;
        }
        // The view timer runs at 100 ms. Revoke on the first contradictory
        // sample; only entry into Accessory fullscreen is debounced.
        if (stable_ < kStableSamples) ++stable_;
        return stable_ == kStableSamples;
    }

private:
    static constexpr unsigned kStableSamples = 5;
    unsigned stable_ = 0;
};

} // namespace gameplay
