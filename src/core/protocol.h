/* SPDX-License-Identifier: MIT */
#ifndef DC_PROTOCOL_H
#define DC_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { DC_VID = 0x3633, DC_REPORT_SIZE = 64, DC_MAX_C = 199 };
enum dc_family { DC_FAMILY_AUTO = 0, DC_DIGITAL = 1, DC_AG_TWO_DIGIT = 2 };

struct dc_device {
    uint16_t vid, pid;
    enum dc_family family;
    const char *name;
};

extern const struct dc_device dc_devices[];
extern const size_t dc_device_count;

/* A zero filter selects any supported PID. */
const struct dc_device *dc_match(unsigned vid, unsigned pid, unsigned filter);
bool dc_product_compatible(const struct dc_device *device, const char *product);
enum dc_family dc_device_family(const struct dc_device *device, enum dc_family requested);
/* False means the selected family has no initialization report. */
bool dc_init_report(uint8_t report[DC_REPORT_SIZE], enum dc_family family);
void dc_temp_report(uint8_t report[DC_REPORT_SIZE], enum dc_family family, int milli_c,
                    bool fahrenheit, unsigned alarm_c);

#endif
