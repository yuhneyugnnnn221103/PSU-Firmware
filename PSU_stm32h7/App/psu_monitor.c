#include <stddef.h>
#include <string.h>
#include "psu_monitor.h"
#include "psu_trip.h"

static void put24(uint8_t *d, uint32_t v)
{
    d[0] = (uint8_t)(v >> 16); d[1] = (uint8_t)(v >> 8); d[2] = (uint8_t)v;
}

void PsuMon_Build(uint8_t *f, const psu_mon_t *m)
{
    Psu_FrameBegin(f, PSU_LEN_MONITOR, PSU_CMD_MONITOR);     /* cum 2..4, Supply, RTC, du phong = 0 */

    /* Cum 1: DCM n -> I_OUT_ADC(n+1) o byte 5 + 6n, TEMP_ADC(n+1) o byte 8 + 6n; kenh khong tuoi gui 0 */
    for (uint8_t n = 0; n < PSU_DCM_PER_CLUSTER; n++) {
        if ((m->fresh_mask & (1u << n)) == 0u) continue;
        put24(&f[PSU_MON_OFF_CLUSTER1 + 6u * n],      m->cur24[n]);
        put24(&f[PSU_MON_OFF_CLUSTER1 + 6u * n + 3u], (uint32_t)(uint16_t)m->temp[n]);
    }

    if (m->trip != NULL) memcpy(&f[PSU_MON_OFF_TRIP], m->trip, PSU_TRIP_BYTES);

    uint8_t *x = &f[PSU_MON_OFF_EXT];
    x[0] = (uint8_t)((m->pwr_bits & 0x0Fu) | ((m->ft_bits & 0x0Fu) << 4));
    for (uint8_t c = 0; c < PSU_CLUSTERS; c++) {
        uint8_t *e = &x[1u + 4u * c];
        e[0] = m->safe_state[c];
        e[1] = (uint8_t)(m->trip_count[c] >> 8);
        e[2] = (uint8_t)m->trip_count[c];
        e[3] = m->last_cause[c];
    }
    x[17] = (uint8_t)m->slot;
    x[18] = m->last_cmd;
    x[19] = m->last_result;
    x[20] = (uint8_t)(m->last_count >> 8);  x[21] = (uint8_t)m->last_count;
    x[22] = (uint8_t)(m->rx_badcrc >> 8);   x[23] = (uint8_t)m->rx_badcrc;
    x[24] = (uint8_t)(m->tx_skipped >> 8);  x[25] = (uint8_t)m->tx_skipped;
    x[26] = (uint8_t)(m->uptime_s >> 24);   x[27] = (uint8_t)(m->uptime_s >> 16);
    x[28] = (uint8_t)(m->uptime_s >> 8);    x[29] = (uint8_t)m->uptime_s;
    x[30] = (uint8_t)PSU_PROTO_REV;

    Psu_FrameSeal(f, PSU_LEN_MONITOR);
}
