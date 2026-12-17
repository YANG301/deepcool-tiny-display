/* SPDX-License-Identifier: MIT */
#include "protocol.h"
#include <string.h>

/* Verified DeepCool VID 0x3633 64-byte HID digital cooler whitelist.
 * PIDs with incompatible protocols (e.g. 0005 CH560, 0009 MYSTIQUE,
 * 0010..0012 DIGITAL PRO) are intentionally excluded. */
const struct dc_device dc_devices[] = {
    {DC_VID, 0x0001, DC_DIGITAL, "AK400 DIGITAL"},
    {DC_VID, 0x0002, DC_DIGITAL, "AK620 DIGITAL"},
    {DC_VID, 0x0003, DC_DIGITAL, "AK500 DIGITAL"},
    {DC_VID, 0x0004, DC_DIGITAL, "AK500S DIGITAL"},
    {DC_VID, 0x0008, DC_AG_TWO_DIGIT, "AG400 / AG620 DIGITAL"}
};
const size_t dc_device_count = sizeof(dc_devices) / sizeof(dc_devices[0]);

static bool contains_ci(const char *haystack, const char *needle)
{
    if (!haystack || !needle || !*needle)
        return false;
    for (; *haystack; ++haystack) {
        size_t i = 0;
        while (needle[i]) {
            char a = haystack[i];
            char b = needle[i];
            if (a >= 'a' && a <= 'z')
                a = (char)(a - 32);
            if (b >= 'a' && b <= 'z')
                b = (char)(b - 32);
            if (a != b)
                break;
            ++i;
        }
        if (!needle[i])
            return true;
    }
    return false;
}

static bool has_word_ci(const char *text, const char *word)
{
    if (!text || !word || !*word)
        return false;
    for (size_t i = 0; text[i]; ++i) {
        bool left_ok = (i == 0) || (text[i - 1] == ' ' || text[i - 1] == '-' || text[i - 1] == '_');
        if (!left_ok)
            continue;
        size_t j = 0;
        while (word[j]) {
            char a = text[i + j];
            char b = word[j];
            if (a >= 'a' && a <= 'z')
                a = (char)(a - 32);
            if (b >= 'a' && b <= 'z')
                b = (char)(b - 32);
            if (a != b)
                break;
            ++j;
        }
        if (!word[j]) {
            char next = text[i + j];
            if (!next || next == ' ' || next == '-' || next == '_')
                return true;
        }
    }
    return false;
}

const struct dc_device *dc_match(unsigned vid, unsigned pid, unsigned filter)
{
    if (filter && pid != filter)
        return NULL;
    for (size_t i = 0; i < dc_device_count; ++i) {
        if (vid == dc_devices[i].vid && pid == dc_devices[i].pid)
            return &dc_devices[i];
    }
    return NULL;
}

bool dc_product_compatible(const struct dc_device *device, const char *product)
{
    if (!device)
        return false;
    if (!product || !*product)
        return true;
    /* Guard against incompatible DeepCool families that reuse a vendor ID. */
    if (contains_ci(product, "MYSTIQUE") || contains_ci(product, "MORPHEUS") ||
        contains_ci(product, "CH560") || has_word_ci(product, "PRO") ||
        has_word_ci(product, "SE"))
        return false;
    return true;
}

enum dc_family dc_device_family(const struct dc_device *device, enum dc_family requested)
{
    if (requested != DC_FAMILY_AUTO)
        return requested;
    return device ? device->family : DC_DIGITAL;
}

/* Independent encoder using the published AK and AG layouts. The report ID
 * occupies byte zero on both Win32 HID and Linux hidraw. */
bool dc_init_report(uint8_t report[DC_REPORT_SIZE], enum dc_family family)
{
    if (family != DC_DIGITAL)
        return false;
    memset(report, 0, DC_REPORT_SIZE);
    report[0] = 0x10;
    report[1] = 0xaa;
    return true;
}

void dc_temp_report(uint8_t report[DC_REPORT_SIZE], enum dc_family family, int milli_c,
                    bool fahrenheit, unsigned alarm_c)
{
    int clamped = milli_c < 0 ? 0 : milli_c;
    if (clamped > DC_MAX_C * 1000)
        clamped = DC_MAX_C * 1000;

    /* Convert before rounding, once. Compare the original Celsius reading. */
    bool alarm = milli_c >= (int)alarm_c * 1000;
    int value = (clamped + 500) / 1000;
    memset(report, 0, DC_REPORT_SIZE);
    report[0] = 0x10;
    if (family == DC_AG_TWO_DIGIT) {
        if (value > 99)
            value = 99;
        report[1] = 0x13;
        report[3] = (uint8_t)(value / 10);
        report[4] = (uint8_t)(value % 10);
        report[5] = alarm;
        return;
    }
    if (fahrenheit)
        value = 32 + (clamped * 9 + 2500) / 5000;
    report[1] = fahrenheit ? 0x23 : 0x13;
    report[2] = 1; /* Minimum bar, independent of CPU load. */
    report[3] = (uint8_t)(value / 100);
    report[4] = (uint8_t)(value / 10 % 10);
    report[5] = (uint8_t)(value % 10);
    report[6] = alarm;
}
