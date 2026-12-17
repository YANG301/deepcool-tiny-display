/* SPDX-License-Identifier: MIT */
#include "platform.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int probe(const struct dc_config *cfg)
{
    struct sensor sensor = {.fd = -1};
    int milli;
    if (sensor_read(&sensor, cfg->hwmon, &milli)) {
        perror(cfg->hwmon ? cfg->hwmon : "hwmon");
        return 1;
    }
    printf("%.3f C  %s  [%s]\n", milli / 1000.0,
           cfg->hwmon ? cfg->hwmon : sensor.path, sensor.source);
    if (sensor.fd >= 0)
        close(sensor.fd);
    return 0;
}

static int control(bool stop)
{
    struct runtime rt;
    int rc = runtime_open(&rt, false);
    if (!rc)
        rc = runtime_control(&rt, stop);
    int error = errno;
    runtime_close(&rt, false);
    if (!rc)
        return 0;
    if (error == ENOENT || error == ESRCH) {
        if (!stop)
            puts("not running");
        return stop ? 0 : 3;
    }
    fprintf(stderr, "Cannot access worker: %s\n", strerror(error));
    return 1;
}

static int loop(const struct dc_config *cfg, struct runtime *rt, const sigset_t *signals)
{
    struct sensor sensor = {.fd = -1};
    struct display display = {.fd = -1, .family = DC_FAMILY_AUTO};
    int result = 0;
    unsigned long sent = 0;
    char last_error[256] = "";
    const struct timespec timeout = {
        .tv_sec = cfg->interval_ms / 1000,
        .tv_nsec = (long)(cfg->interval_ms % 1000) * 1000000L
    };
    for (;;) {
        char line[256];
        int milli;
        const char *source = NULL;
        if (sensor_read(&sensor, cfg->hwmon, &milli))
            source = "hwmon";
        else if (cooler_send(&display, cfg, milli))
            source = "hidraw";
        if (source) {
            snprintf(line, sizeof(line), "%s: %s", source, strerror(errno));
            if (strcmp(last_error, line)) {
                fprintf(stderr, "%s\n", line);
                strcpy(last_error, line);
            }
        } else {
            last_error[0] = '\0';
            snprintf(line, sizeof(line), "temperature=%.3f C sent=%lu", milli / 1000.0, ++sent);
        }
        if (cfg->command == DC_ONCE) {
            result = source ? 1 : 0;
            break;
        }
        if (runtime_publish(rt, line)) {
            perror("Publish status");
            result = 1;
            break;
        }
        /* Signals stay pending even if they arrive just before this wait. */
        if (sigtimedwait(signals, NULL, &timeout) >= 0)
            break;
        if (errno != EAGAIN && errno != EINTR) {
            perror("sigtimedwait");
            result = 1;
            break;
        }
    }
    if (display.fd >= 0)
        close(display.fd);
    if (sensor.fd >= 0)
        close(sensor.fd);
    return result;
}

static int worker(const struct dc_config *cfg)
{
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &signals, NULL)) {
        perror("sigprocmask");
        return 1;
    }
    struct runtime rt;
    if (runtime_open(&rt, true)) {
        perror("Cannot open private runtime directory or PID file");
        runtime_close(&rt, false);
        return 1;
    }
    if (runtime_start(&rt)) {
        perror("Cannot lock PID file (worker already running?)");
        runtime_close(&rt, false);
        return 1;
    }
    int result = loop(cfg, &rt, &signals);
    runtime_close(&rt, true);
    return result;
}

int main(int argc, char **argv)
{
    struct dc_config cfg;
    const char *error = dc_parse_args(&cfg, argc, argv);
    if (error) {
        fprintf(stderr, "%s\n", error);
        return 2;
    }
    switch (cfg.command) {
    case DC_HELP: fputs(dc_usage, stdout); return 0;
    case DC_SHOW_VERSION: puts(DC_NAME " " DC_APP_VERSION); return 0;
    case DC_LIST: return list_devices(cfg.pid);
    case DC_PROBE: return probe(&cfg);
    case DC_STOP: return control(true);
    case DC_STATUS: return control(false);
    case DC_SELF_TEST: {
        int code = dc_self_test();
        puts(code ? "Self-test failed" : "Self-test passed");
        return code;
    }
    default: return worker(&cfg);
    }
}
