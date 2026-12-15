#include <stddef.h>
#include <string.h>
#include "psu_monitor.h"
#include "psu_trip.h"

static void put16(uint8_t *d, uint16_t v) { d[0] = (uint8_t)(v >> 8); d[1] = (uint8_t)v; }
static void put24(uint8_t *d, uint32_t v)
{
    d[0] = (uint8_t)(v >> 16); d[1] = (uint8_t)(v >> 8); d[2] = (uint8_t)v;
}

void PsuMon_Build(uint8_t *f, const psu_mon_t *m)
{
    Psu_FrameBegin(f, PSU_LEN_MONITOR, PSU_CMD_I4_MONITOR);     /* du phong = 0 */

    for (uint8_t i = 0; i < PSU_INA_COUNT; i++) {
        if ((m->fresh_mask & (1u << i)) == 0u) continue;        /* kenh khong tuoi gui 00 */
        uint8_t *p = &f[PSU_MON_OFF_INA + PSU_MON_INA_STRIDE * i];
        put24(&p[0], m->vbus24[i]);
        put24(&p[3], m->cur24[i]);
        put24(&p[6], (uint32_t)(uint16_t)m->temp[i]);
    }

    f[PSU_MON_OFF_FLAGS] = (uint8_t)((m->fresh_mask & 0x0Fu) | ((m->cfg_ok_mask & 0x0Fu) << 4));
    f[PSU_MON_OFF_PWR]   = (uint8_t)(m->pwr_bits & 0x0Fu);
    for (uint8_t c = 0; c < PSU_CLUSTERS; c++) {
        f[PSU_MON_OFF_STATE + c] = m->safe_state[c];
        put16(&f[PSU_MON_OFF_TRIPCNT + 2u * c], m->trip_count[c]);
        f[PSU_MON_OFF_CAUSE + c] = m->last_cause[c];
    }
    if (m->trip != NULL) memcpy(&f[PSU_MON_OFF_TRIP], m->trip, PSU_TRIP_BYTES);

    f[PSU_MON_OFF_SLOT]    = (uint8_t)m->slot;
    f[PSU_MON_OFF_LASTCMD] = m->last_cmd;
    f[PSU_MON_OFF_LASTRES] = m->last_result;
    put16(&f[PSU_MON_OFF_CMDCNT], m->last_count);
    put16(&f[PSU_MON_OFF_BADCRC], m->rx_badcrc);
    put16(&f[PSU_MON_OFF_TXSKIP], m->tx_skipped);
    f[PSU_MON_OFF_UPTIME + 0] = (uint8_t)(m->uptime_s >> 24);
    f[PSU_MON_OFF_UPTIME + 1] = (uint8_t)(m->uptime_s >> 16);
    f[PSU_MON_OFF_UPTIME + 2] = (uint8_t)(m->uptime_s >> 8);
    f[PSU_MON_OFF_UPTIME + 3] = (uint8_t)m->uptime_s;
    f[PSU_MON_OFF_REV]  = (uint8_t)PSU_I4_PROTO_REV;
    f[PSU_MON_OFF_TYPE] = (uint8_t)PSU_TYPE_INA4;

    Psu_FrameSeal(f, PSU_LEN_MONITOR);
}
