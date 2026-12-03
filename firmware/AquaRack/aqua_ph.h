#pragma once
#include <math.h>
#include "settings.h"

enum class PhSource { Unavailable, Simulated, Measured };
struct PhReading { float value; PhSource source; };

inline PhReading readPh()
{
    if (ENABLE_SIMULATED_PH) return {SIMULATED_PH, PhSource::Simulated};
    // A replacement sensor should supply a calibrated value and Measured here.
    return {NAN, PhSource::Unavailable};
}
