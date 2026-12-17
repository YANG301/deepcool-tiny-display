/* SPDX-License-Identifier: MIT */
#ifndef DC_WIN_H
#define DC_WIN_H

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include "config.h"
#include "protocol.h"

struct sensor {
    unsigned family;
    bool intel;
    char brand[49];
    HANDLE driver;
    HANDLE pci;
};

struct cooler {
    HANDLE device;
    HANDLE done;
    enum dc_family family;
};

/* ToolBox ABI. The field offsets, mapping name and state numbers are fixed. */
#define STATUS_MAPPING L"Local\\LightCoolerTemperatureStatus"
enum { ST_START, ST_OK, ST_DRIVER, ST_SENSOR, ST_COOLER, ST_CPU, ST_PROBE };
typedef struct {
    volatile LONG state;
    DWORD error;
    DWORD temperatureMilli;
    DWORD sent;
    ULONGLONG updatedTick;
} STATUS;

typedef char check_status_layout[sizeof(STATUS) == 24 &&
                                offsetof(STATUS, updatedTick) == 16 ? 1 : -1];
DWORD show_status(void);
DWORD probe(void);
void print_failure(LONG state, DWORD error);

bool detect_cpu(struct sensor *s);
DWORD sensor_open(struct sensor *s);
DWORD sensor_read(struct sensor *s, int *milli);
void sensor_close(struct sensor *s);
DWORD embedded_module(void **bytes, DWORD *size);

DWORD cooler_send(struct cooler *c, const struct dc_config *cfg, HANDLE stop, int milli);
void cooler_close(struct cooler *c);
DWORD list_devices(unsigned filter);

DWORD sibling_path(WCHAR path[MAX_PATH], const WCHAR *name);
void print_text(const char *text);
bool print_wide(const WCHAR *text);

#endif
