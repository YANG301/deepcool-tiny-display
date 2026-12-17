/* SPDX-License-Identifier: MIT */
#ifndef DC_CONFIG_H
#define DC_CONFIG_H

#include "protocol.h"

#define DC_NAME "deepcool-tiny-display"
#define DC_APP_VERSION "1.0.0"

enum dc_command {
    DC_RUN, DC_ONCE, DC_PROBE, DC_LIST, DC_STATUS, DC_STOP,
    DC_SELF_TEST, DC_SHOW_VERSION, DC_HELP
};

struct dc_config {
    enum dc_command command;
    enum dc_family family;
    unsigned interval_ms;
    unsigned alarm_c;
    unsigned pid;
    const char *hwmon;
    bool fahrenheit;
};

extern const char dc_usage[];
/* argv includes argv[0]. Returns NULL on success, otherwise a static message. */
const char *dc_parse_args(struct dc_config *cfg, int argc, char *const argv[]);
int dc_self_test(void);

#endif
