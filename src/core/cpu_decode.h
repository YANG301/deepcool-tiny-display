/* SPDX-License-Identifier: MIT */
#ifndef DC_CPU_DECODE_H
#define DC_CPU_DECODE_H

#include <stdbool.h>
#include <stdint.h>

enum {
    DC_AMD_TEMP = 0x00059800,
    DC_INTEL_STATUS = 0x19c,
    DC_INTEL_TARGET = 0x1a2,
    DC_CPU_TEMP_MIN_MILLI = -10000,
    DC_CPU_TEMP_MAX_MILLI = 150000
};

/* All temperatures are in millidegrees Celsius. Failure leaves *out intact. */
bool dc_amd_family(unsigned family);
bool dc_decode_amd(unsigned family, const char *brand, uint64_t smn, int *out);
bool dc_decode_intel(uint64_t status, uint64_t target, int *out);
bool dc_temp_sane(int milli_c);
bool dc_hwmon_parse(const char *text, int *out);
bool dc_hwmon_parse_cpu(const char *text, int *out);
int dc_hwmon_score(const char *chip, const char *label);
int dc_thermal_zone_score(const char *type);

#endif
