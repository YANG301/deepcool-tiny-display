/* SPDX-License-Identifier: MIT */
#include "platform.h"
#include "cpu_decode.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#if defined(__linux__) && !defined(DC_TEST_MOCK)
#include <linux/hidraw.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#endif

/* Only the integration-test binary overrides these roots. */
#ifndef DC_SYS_CLASS
#define DC_SYS_CLASS "/sys/class"
#endif
#ifndef DC_DEV
#define DC_DEV "/dev"
#endif
#define HWMON DC_SYS_CLASS "/hwmon"
#define THERMAL DC_SYS_CLASS "/thermal"
#define HIDRAW DC_SYS_CLASS "/hidraw"

static bool numbered(const char *name, const char *prefix, const char *suffix)
{
    size_t start = strlen(prefix);
    if (strncmp(name, prefix, start))
        return false;
    size_t digits = strspn(name + start, "0123456789");
    return digits && !strcmp(name + start + digits, suffix);
}

/* sysfs text attributes fit in a single read. Reject truncation and NULs. */
static int read_text(int fd, char *buf, size_t size)
{
    ssize_t n = pread(fd, buf, size - 1, 0);
    if (n < 0)
        return -1;
    if (!n || (size_t)n == size - 1 || memchr(buf, '\0', (size_t)n)) {
        errno = EINVAL;
        return -1;
    }
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
        --n;
    buf[n] = '\0';
    return 0;
}

static int attribute(int dir, const char *name, char *buf, size_t size)
{
    int fd = openat(dir, name, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0)
        return -1;
    int result = read_text(fd, buf, size);
    int saved = errno;
    close(fd);
    errno = saved;
    return result;
}

static int read_milli(int fd, int *milli)
{
    char buf[64];
    if (read_text(fd, buf, sizeof(buf)))
        return -1;
    if (!dc_hwmon_parse_cpu(buf, milli)) {
        errno = EINVAL;
        return -1;
    }
    return 0;
}

static void scan_chip(DIR *chip, const char *path, struct sensor *selected,
                      int *best, int *milli)
{
    char name[64];
    int dir = dirfd(chip);
    if (attribute(dir, "name", name, sizeof(name)))
        return;
    struct dirent *entry;
    while ((entry = readdir(chip))) {
        const char *file = entry->d_name;
        if (!numbered(file, "temp", "_input"))
            continue;
        char key[64], label[128];
        if (strlen(file) >= sizeof(key))
            continue;
        strcpy(key, file);
        strcpy(strchr(key, '_'), "_label");
        if (attribute(dir, key, label, sizeof(label)))
            label[0] = '\0';
        int score = dc_hwmon_score(name, label);
        if (score <= *best || strlen(path) + strlen(file) + 2 > sizeof(selected->path))
            continue;
        int fd = openat(dir, file, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0)
            continue;
        if (read_milli(fd, milli)) {
            close(fd);
            continue;
        }
        if (selected->fd >= 0)
            close(selected->fd);
        selected->fd = fd;
        *best = score;
        snprintf(selected->path, sizeof(selected->path), "%s/%s", path, file);
        if (label[0])
            snprintf(selected->source, sizeof(selected->source), "%s:%s", name, label);
        else
            snprintf(selected->source, sizeof(selected->source), "%s", name);
    }
}

static void scan_thermal(struct sensor *selected, int *best, int *milli)
{
    DIR *root = opendir(THERMAL);
    if (!root)
        return;
    struct dirent *entry;
    while ((entry = readdir(root))) {
        if (!numbered(entry->d_name, "thermal_zone", ""))
            continue;
        char dirpath[sizeof(THERMAL) + NAME_MAX + 1];
        snprintf(dirpath, sizeof(dirpath), "%s/%s", THERMAL, entry->d_name);
        int zdir = open(dirpath, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (zdir < 0)
            continue;
        char type[64];
        if (!attribute(zdir, "type", type, sizeof(type))) {
            int score = dc_thermal_zone_score(type);
            if (score > *best && strlen(dirpath) + sizeof("/temp") <= sizeof(selected->path)) {
                int fd = openat(zdir, "temp", O_RDONLY | O_CLOEXEC | O_NONBLOCK);
                if (fd >= 0) {
                    if (!read_milli(fd, milli)) {
                        if (selected->fd >= 0)
                            close(selected->fd);
                        selected->fd = fd;
                        *best = score;
                        snprintf(selected->path, sizeof(selected->path), "%s/temp", dirpath);
                        snprintf(selected->source, sizeof(selected->source), "thermal:%s", type);
                    } else {
                        close(fd);
                    }
                }
            }
        }
        close(zdir);
    }
    closedir(root);
}

static int discover(struct sensor *sensor, int *milli)
{
    int best = 0;
    DIR *root = opendir(HWMON);
    if (root) {
        struct dirent *entry;
        while ((entry = readdir(root))) {
            if (!numbered(entry->d_name, "hwmon", ""))
                continue;
            char path[sizeof(HWMON) + NAME_MAX + 1];
            snprintf(path, sizeof(path), "%s/%s", HWMON, entry->d_name);
            DIR *chip = opendir(path);
            if (chip) {
                scan_chip(chip, path, sensor, &best, milli);
                closedir(chip);
            }
        }
        closedir(root);
    }
    scan_thermal(sensor, &best, milli);
    if (!best) {
        errno = ENODEV;
        return -1;
    }
    return 0;
}

int sensor_read(struct sensor *sensor, const char *manual, int *milli)
{
    if (manual) {
        char text[64];
        if (attribute(AT_FDCWD, manual, text, sizeof(text)))
            return -1;
        if (dc_hwmon_parse_cpu(text, milli)) {
            snprintf(sensor->source, sizeof(sensor->source), "manual");
            return 0;
        }
        errno = EINVAL;
        return -1;
    }
    if (sensor->fd >= 0) {
        if (!read_milli(sensor->fd, milli))
            return 0;
        close(sensor->fd);
        sensor->fd = -1;
    }
    return discover(sensor, milli);
}

static const struct dc_device *identify(int dir, const char *node, unsigned filter)
{
    char path[NAME_MAX + sizeof("/device/uevent")], data[4096];
    snprintf(path, sizeof(path), "%s/device/uevent", node);
    if (attribute(dir, path, data, sizeof(data)))
        return NULL;

    const char prefix[] = "HID_ID=0003:00003633:";
    char *product = NULL, *save;
    unsigned pid = 0;
    for (char *line = strtok_r(data, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        if (!strncmp(line, "HID_NAME=", 9))
            product = line + 9;
        if (strncmp(line, prefix, sizeof(prefix) - 1))
            continue;
        const char *id = line + sizeof(prefix) - 1;
        if (strlen(id) == 8 && strspn(id, "0123456789abcdefABCDEF") == 8)
            pid = (unsigned)strtoul(id, NULL, 16);
    }
    const struct dc_device *d = dc_match(DC_VID, pid, filter);
    return dc_product_compatible(d, product) ? d : NULL;
}

static bool verify_open_hidraw(int fd, const struct dc_device *d)
{
#if defined(__linux__) && !defined(DC_TEST_MOCK)
    struct hidraw_devinfo info;
    if (ioctl(fd, HIDIOCGRAWINFO, &info) < 0)
        return false;
    if (info.bustype != BUS_USB || (uint16_t)info.vendor != d->vid ||
        (uint16_t)info.product != d->pid)
        return false;
#else
    (void)fd;
    (void)d;
#endif
    return true;
}

static int send_report(int fd, const uint8_t *report)
{
    ssize_t n = write(fd, report, DC_REPORT_SIZE);
    if (n == DC_REPORT_SIZE)
        return 0;
    if (n >= 0)
        errno = EIO; /* A second write would start a different HID report. */
    return -1;
}

/* In listing mode no device nodes are opened. On connect, validate the
 * identity again after open in case a hidraw number was recycled. */
static int scan_displays(unsigned filter, const struct dc_config *cfg, enum dc_family *out_family)
{
    DIR *root = opendir(HIDRAW);
    if (!root)
        return -1;
    int fd = -1, error = ENODEV, count = 0;
    struct dirent *entry;
    while ((entry = readdir(root))) {
        const char *node = entry->d_name;
        if (!numbered(node, "hidraw", ""))
            continue;
        const struct dc_device *d = identify(dirfd(root), node, filter);
        if (!d)
            continue;
        char path[sizeof(DC_DEV) + NAME_MAX + 1];
        snprintf(path, sizeof(path), "%s/%s", DC_DEV, node);
        if (!cfg) {
            printf("  %04x:%04x  %s  %s\n", d->vid, d->pid, d->name, path);
            ++count;
            continue;
        }
        enum dc_family fam = dc_device_family(d, cfg->family);
        if (fam == DC_AG_TWO_DIGIT && cfg->fahrenheit) {
            error = ENOTSUP;
            continue;
        }
        fd = open(path, O_WRONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) {
            error = errno;
            continue;
        }
        if (identify(dirfd(root), node, filter) == d && verify_open_hidraw(fd, d)) {
            uint8_t init[DC_REPORT_SIZE];
            if (!dc_init_report(init, fam) || !send_report(fd, init)) {
                if (out_family)
                    *out_family = fam;
                break;
            }
            error = errno;
        } else {
            error = ENODEV;
        }
        close(fd);
        fd = -1;
    }
    closedir(root);
    if (!cfg)
        return count;
    if (fd < 0)
        errno = error;
    return fd;
}

int list_devices(unsigned filter)
{
    puts("Supported USB IDs");
    for (size_t i = 0; i < dc_device_count; ++i)
        printf("  %04x:%04x  %s\n", dc_devices[i].vid, dc_devices[i].pid, dc_devices[i].name);
    puts("Attached displays");
    int found = scan_displays(filter, NULL, NULL);
    if (found < 0 && errno != ENOENT) {
        perror(HIDRAW);
        return 1;
    }
    if (found <= 0)
        puts("  none");
    return 0;
}

int cooler_send(struct display *disp, const struct dc_config *cfg, int milli)
{
    if (disp->fd < 0) {
        disp->fd = scan_displays(cfg->pid, cfg, &disp->family);
        if (disp->fd < 0)
            return -1;
    }
    uint8_t report[DC_REPORT_SIZE];
    dc_temp_report(report, disp->family, milli, cfg->fahrenheit, cfg->alarm_c);
    if (!send_report(disp->fd, report))
        return 0;
    int error = errno;
    close(disp->fd);
    disp->fd = -1;
    disp->family = DC_FAMILY_AUTO;
    errno = error;
    return -1;
}
