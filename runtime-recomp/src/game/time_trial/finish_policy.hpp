#pragma once
namespace dkr::runtime::time_trial {
// A single-lap standalone course can advance the retail counter again during
// the finish transition. Never credit that transition without the finish bit.
constexpr unsigned completed_laps(unsigned raw, unsigned required, bool standalone, bool finished) {
    return standalone && required == 1 && raw == 2 && finished ? 1 : raw;
}

// A car loop temporarily changes vehicleID to VEHICLE_LOOPDELOOP. The game
// retains the original vehicle in vehicleIDPrev until the car leaves the loop.
constexpr bool permitted_vehicle(unsigned current, unsigned previous, unsigned selected, bool retail_loop_course,
                                 bool standalone_car) {
    constexpr unsigned loop_vehicle = 4;
    return current == selected ||
           (current == loop_vehicle && previous == selected && (retail_loop_course || standalone_car));
}
} // namespace dkr::runtime::time_trial
