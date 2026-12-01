#include "theory/knowledge/instrument.h"

bool instrument_in_range(const Instrument *instrument, int midi) {
    if (instrument == NULL) {
        return false;
    }
    if (!instrument->has_range) {
        return midi >= 0 && midi <= 127;
    }
    return midi >= instrument->lowest && midi <= instrument->highest;
}
