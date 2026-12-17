/* SPDX-License-Identifier: MIT */
#ifndef DC_LINUX_PLATFORM_H
#define DC_LINUX_PLATFORM_H

#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include "protocol.h"
#include <limits.h>

struct sensor {
    int fd;
    char path[PATH_MAX];
    char source[128];
};

struct display {
    int fd;
    enum dc_family family;
};

struct runtime {
    int dir;
    int pidfile;
};

int sensor_read(struct sensor *sensor, const char *manual, int *milli);
int list_devices(unsigned filter);
int cooler_send(struct display *disp, const struct dc_config *cfg, int milli);

int runtime_open(struct runtime *rt, bool create);
int runtime_control(struct runtime *rt, bool stop);
int runtime_start(struct runtime *rt);
int runtime_publish(struct runtime *rt, const char *line);
void runtime_close(struct runtime *rt, bool owner);

#endif
