/* SPDX-License-Identifier: MIT */
#include "config.h"
#include "protocol.h"
#include <string.h>

const char dc_usage[] =
    DC_NAME " " DC_APP_VERSION " [options] [command]\n"
    "With no command, refresh one supported display until stopped.\n"
    "  --interval <ms>     Refresh every 500..60000 ms (default 2000)\n"
    "  --alarm <C>         Alarm at 0..199 Celsius (default 90)\n"
    "  --fahrenheit, -F    Display degrees Fahrenheit (AK three-digit only)\n"
    "  --pid <hex>         Select one supported USB PID, e.g. 0004 or 0x0004\n"
    "  --ag-2digit         Force two-digit AG layout (auto-enabled for PID 0008)\n"
    "  --hwmon <path>      Linux temperature input in millidegrees Celsius\n"
    "  --once              Send one reading and exit\n"
    "  --probe             Read temperature without writing to USB\n"
    "  --list-devices      List supported IDs and attached displays\n"
    "  --status            Show worker status\n"
    "  --stop              Request worker shutdown\n"
    "  --self-test         Run offline checks\n"
    "  --version, -V       Print version\n"
    "  --help, -h          Show this help\n";

static bool number(const char *s, unsigned base, unsigned max, unsigned *out)
{
    if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
        s += 2;
    if (!*s)
        return false;
    unsigned value = 0;
    for (; *s; ++s) {
        unsigned digit;
        if (*s >= '0' && *s <= '9')
            digit = (unsigned)(*s - '0');
        else if (*s >= 'a' && *s <= 'f')
            digit = (unsigned)(*s - 'a' + 10);
        else if (*s >= 'A' && *s <= 'F')
            digit = (unsigned)(*s - 'A' + 10);
        else
            return false;
        if (digit >= base || value > (max - digit) / base)
            return false;
        value = value * base + digit;
    }
    *out = value;
    return true;
}

const char *dc_parse_args(struct dc_config *cfg, int argc, char *const argv[])
{
    static const struct {
        const char *name;
        enum dc_command command;
    } commands[] = {
        {"--once", DC_ONCE}, {"--probe", DC_PROBE}, {"--list-devices", DC_LIST},
        {"--status", DC_STATUS}, {"--stop", DC_STOP}, {"--self-test", DC_SELF_TEST},
        {"--version", DC_SHOW_VERSION}, {"-V", DC_SHOW_VERSION},
        {"--help", DC_HELP}, {"-h", DC_HELP}
    };
    *cfg = (struct dc_config){.family = DC_FAMILY_AUTO, .interval_ms = 2000, .alarm_c = 90};
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "--interval")) {
            if (++i >= argc || !number(argv[i], 10, 60000, &cfg->interval_ms) ||
                cfg->interval_ms < 500)
                return "--interval requires 500..60000 milliseconds";
        } else if (!strcmp(arg, "--alarm")) {
            if (++i >= argc || !number(argv[i], 10, DC_MAX_C, &cfg->alarm_c))
                return "--alarm requires 0..199 degrees Celsius";
        } else if (!strcmp(arg, "--fahrenheit") || !strcmp(arg, "-F")) {
            cfg->fahrenheit = true;
        } else if (!strcmp(arg, "--ag-2digit")) {
            cfg->family = DC_AG_TWO_DIGIT;
        } else if (!strcmp(arg, "--pid")) {
            if (++i >= argc || !number(argv[i], 16, UINT16_MAX, &cfg->pid) ||
                !dc_match(DC_VID, cfg->pid, 0))
                return "--pid requires a supported hex PID (see --list-devices)";
        } else if (!strcmp(arg, "--hwmon")) {
            if (++i >= argc || !*argv[i] || !strncmp(argv[i], "--", 2))
                return "--hwmon requires a temperature file path";
            cfg->hwmon = argv[i];
        } else {
            size_t j = 0;
            for (; j < sizeof(commands) / sizeof(commands[0]); ++j)
                if (!strcmp(arg, commands[j].name))
                    break;
            if (j == sizeof(commands) / sizeof(commands[0]))
                return "Unknown argument (see --help)";
            if (cfg->command != DC_RUN)
                return "Choose only one command (see --help)";
            cfg->command = commands[j].command;
        }
    }
    if (cfg->family == DC_AG_TWO_DIGIT) {
        if (!cfg->pid)
            cfg->pid = 8;
        const struct dc_device *d = dc_match(DC_VID, cfg->pid, 0);
        if (!d || d->family != DC_AG_TWO_DIGIT || cfg->fahrenheit)
            return "--ag-2digit requires PID 0008 and Celsius";
    } else if (cfg->pid) {
        const struct dc_device *d = dc_match(DC_VID, cfg->pid, 0);
        if (d && d->family == DC_AG_TWO_DIGIT && cfg->fahrenheit)
            return "Two-digit AG displays (PID 0008) support Celsius only";
    }
    return NULL;
}
