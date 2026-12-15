#include <string.h>
#include "psu_trip.h"

static uint8_t s_trip[PSU_TRIP_BYTES];

void PsuTrip_Init(void)
{
    memset(s_trip, 0, sizeof(s_trip));
}

bool PsuTrip_Set(uint8_t byte_idx, uint8_t mask)
{
    if (byte_idx >= PSU_TRIP_BYTES) return false;
    const bool fresh = (s_trip[byte_idx] & mask) != mask;
    s_trip[byte_idx] |= mask;
    return fresh;
}

uint8_t PsuTrip_FirstCause(const uint8_t *idx, uint8_t n)
{
    for (uint8_t k = 0; k < n; k++) {
        const uint8_t b = idx[k];
        if (b >= PSU_TRIP_BYTES) continue;
        for (uint8_t bit = 0; bit < 8u; bit++) {
            if (s_trip[b] & (1u << bit)) return (uint8_t)(b * 8u + bit);
        }
    }
    return PSU_TRIP_CAUSE_NONE;
}

void PsuTrip_Clear(void)
{
    memset(s_trip, 0, sizeof(s_trip));
}

bool PsuTrip_Any(void)
{
    for (uint8_t i = 0; i < PSU_TRIP_BYTES; i++) if (s_trip[i] != 0u) return true;
    return false;
}

const uint8_t *PsuTrip_Bytes(void)
{
    return s_trip;
}
