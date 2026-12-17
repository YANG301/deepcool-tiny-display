/* SPDX-License-Identifier: MIT */
#include "config.h"
#include "cpu_decode.h"
#include "protocol.h"

/* Keep the original Windows diagnostic exit codes 1..6. */
int dc_self_test(void)
{
    uint8_t report[DC_REPORT_SIZE];
    dc_temp_report(report, DC_DIGITAL, 47500, false, 90);
    if (report[0] != 0x10 || report[1] != 0x13 || report[2] != 1 ||
        report[3] || report[4] != 4 || report[5] != 8 || report[6])
        return 1;
    for (size_t i = 7; i < sizeof(report); ++i)
        if (report[i])
            return 2;
    dc_temp_report(report, DC_DIGITAL, 100000, false, 90);
    if (report[3] != 1 || report[4] || report[5] || !report[6])
        return 3;
    int milli;
    if (!dc_decode_amd(0x19, NULL, 47u << 24, &milli) || milli != 47000)
        return 4;
    if (!dc_decode_amd(0x19, NULL, (98u << 24) | 0x80000, &milli) || milli != 49000)
        return 5;
    if (dc_decode_amd(0x19, NULL, 0, &milli) ||
        dc_decode_amd(0x19, NULL, UINT32_MAX, &milli))
        return 6;
    if (!dc_decode_intel(0x80300000u, 100u << 16, &milli) || milli != 52000)
        return 9;
    if (!dc_init_report(report, DC_DIGITAL) || report[0] != 0x10 || report[1] != 0xaa || report[2])
        return 10;
    if (!dc_hwmon_parse_cpu("42500\n", &milli) || milli != 42500)
        return 11;
    if (dc_hwmon_parse_cpu("-128000\n", &milli) || dc_hwmon_parse_cpu("255000\n", &milli))
        return 12;
    return 0;
}
