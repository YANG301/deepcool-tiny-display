/* SPDX-License-Identifier: MIT */
#include "cpu_decode.h"
#include <string.h>

bool dc_amd_family(unsigned family)
{
    return family == 0x17 || family == 0x19 || family == 0x1a;
}

static int tctl_offset(const char *brand)
{
    static const struct {
        const char *sku;
        int offset;
    } offsets[] = {
        {"1600X", 20000}, {"1700X", 20000}, {"1800X", 20000}, {"2700X", 10000},
        {"1900X", 27000}, {"1920X", 27000}, {"1950X", 27000},
        {"2920X", 27000}, {"2950X", 27000}, {"2970WX", 27000}, {"2990WX", 27000}
    };
    /* CPUID brand strings contain spaces and a variable core-count suffix. */
    while (brand && *brand) {
        while (*brand == ' ')
            ++brand;
        const char *start = brand;
        while (*brand && *brand != ' ')
            ++brand;
        if (*start < '1' || *start > '2')
            continue;
        size_t n = (size_t)(brand - start);
        for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
            if (strncmp(start, offsets[i].sku, n) == 0 && offsets[i].sku[n] == '\0')
                return offsets[i].offset;
        }
    }
    return 0;
}

bool dc_decode_amd(unsigned family, const char *brand, uint64_t smn, int *out)
{
    if (!out || !dc_amd_family(family) || !smn || smn >= UINT32_MAX)
        return false;
    uint32_t raw = (uint32_t)smn;
    int milli = (int)(raw >> 21) * 125;
    if ((raw & (1u << 19)) || ((raw >> 16) & 3u) == 3u)
        milli -= 49000;
    if (family == 0x17)
        milli -= tctl_offset(brand);
    if (milli <= 0 || milli > 125000)
        return false;
    *out = milli;
    return true;
}

bool dc_decode_intel(uint64_t status, uint64_t target, int *out)
{
    /* IA32_THERM_STATUS[31] validates its seven-bit distance to TjMax. */
    if (!out || !(status & (1u << 31)) || (uint32_t)status == UINT32_MAX)
        return false;
    int tjmax = (int)((target >> 16) & 0xff);
    int delta = (int)((status >> 16) & 0x7f);
    if (tjmax < 50 || tjmax > 125 || delta > tjmax)
        return false;
    *out = (tjmax - delta) * 1000;
    return true;
}

bool dc_temp_sane(int milli_c)
{
    return milli_c >= DC_CPU_TEMP_MIN_MILLI && milli_c <= DC_CPU_TEMP_MAX_MILLI;
}

static bool whitespace(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool dc_hwmon_parse(const char *text, int *out)
{
    if (!out || !text)
        return false;
    while (whitespace(*text))
        ++text;
    bool negative = *text == '-';
    if (negative || *text == '+')
        ++text;
    if (*text < '0' || *text > '9')
        return false;
    int value = 0;
    do {
        value = value * 10 + (*text++ - '0');
        if (value > 273150)
            return false;
    } while (*text >= '0' && *text <= '9');
    while (whitespace(*text))
        ++text;
    if (*text)
        return false;
    *out = negative ? -value : value;
    return true;
}

bool dc_hwmon_parse_cpu(const char *text, int *out)
{
    int parsed;
    if (!dc_hwmon_parse(text, &parsed) || !dc_temp_sane(parsed))
        return false;
    *out = parsed;
    return true;
}

int dc_hwmon_score(const char *chip, const char *label)
{
    if (!chip)
        return 0;
    if (!label)
        label = "";
    if (!strcmp(chip, "k10temp") || !strcmp(chip, "zenpower")) {
        if (!strcmp(label, "Tdie"))
            return 100;
        if (!strcmp(label, "Tctl"))
            return 95;
        return *label ? 0 : 70;
    }
    if (!strcmp(chip, "coretemp")) {
        if (!strcmp(label, "Package id 0"))
            return 90;
        if (!strncmp(label, "Package id ", 11))
            return 80;
        return 60;
    }
    if (!strcmp(chip, "x86_pkg_temp"))
        return 50;
    if (!strcmp(chip, "acpitz"))
        return 10;
    return 0;
}

int dc_thermal_zone_score(const char *type)
{
    if (!type)
        return 0;
    if (!strcmp(type, "x86_pkg_temp"))
        return 45;
    if (!strcmp(type, "acpitz"))
        return 5;
    return 0;
}
