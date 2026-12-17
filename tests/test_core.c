/* SPDX-License-Identifier: MIT */
#include "config.h"
#include "cpu_decode.h"
#include "protocol.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(expr) do {                                                 \
    ++checks;                                                            \
    if (!(expr)) {                                                       \
        fprintf(stderr, "%s:%d failed: %s\n", __FILE__, __LINE__, #expr); \
        exit(1);                                                         \
    }                                                                    \
} while (0)

static void devices(void)
{
    static const struct {
        unsigned pid;
        enum dc_family family;
        const char *name;
    } expected[] = {
        {1, DC_DIGITAL, "AK400 DIGITAL"},
        {2, DC_DIGITAL, "AK620 DIGITAL"},
        {3, DC_DIGITAL, "AK500 DIGITAL"},
        {4, DC_DIGITAL, "AK500S DIGITAL"},
        {8, DC_AG_TWO_DIGIT, "AG400 / AG620 DIGITAL"}
    };
    CHECK(dc_device_count == 5);
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        unsigned pid = expected[i].pid;
        const struct dc_device *d = dc_match(0x3633, pid, 0);
        CHECK(d && d->family == expected[i].family && !strcmp(d->name, expected[i].name));
        CHECK(dc_device_family(d, DC_FAMILY_AUTO) == expected[i].family);
        CHECK(dc_match(DC_VID, pid, pid) == d);
        CHECK(!dc_match(DC_VID, pid, pid + 1));
        CHECK(!dc_match(0xabcd, pid, pid));
        CHECK(dc_product_compatible(d, NULL));
        CHECK(dc_product_compatible(d, ""));
    }
    /* Incompatible DeepCool families must never match the whitelist. */
    CHECK(!dc_match(DC_VID, 5, 0));      /* CH560 */
    CHECK(!dc_match(DC_VID, 9, 0));      /* MYSTIQUE */
    CHECK(!dc_match(DC_VID, 9, 9));
    CHECK(!dc_match(DC_VID, 0x0010, 0)); /* AK400 DIGITAL PRO */
    CHECK(!dc_match(DC_VID, 0x0011, 0)); /* AK500 DIGITAL PRO */
    CHECK(!dc_match(DC_VID, 0x0012, 0)); /* AK620 DIGITAL PRO */
    CHECK(!dc_match(DC_VID, 0xffff, 0xffff));
    CHECK(!dc_match(DC_VID, 0x10004, 0));

    const struct dc_device *ak500s = dc_match(DC_VID, 4, 0);
    const struct dc_device *ag = dc_match(DC_VID, 8, 0);
    CHECK(!dc_product_compatible(NULL, ""));
    CHECK(dc_product_compatible(ak500s, "AK500S-DIGITAL"));
    CHECK(dc_product_compatible(ag, "AG400-DIGITAL"));
    CHECK(!dc_product_compatible(ak500s, "DeepCool Mystique 240"));
    CHECK(!dc_product_compatible(ak500s, "AK400 DIGITAL PRO"));
    CHECK(!dc_product_compatible(ak500s, "AK400-DIGITAL-SE"));
    CHECK(!dc_product_compatible(ak500s, "CH560 DIGITAL"));
}

static void reports(void)
{
    uint8_t buf[64];
    const uint8_t init[64] = {0x10, 0xaa};
    memset(buf, 0xff, sizeof(buf));
    CHECK(dc_init_report(buf, DC_DIGITAL));
    CHECK(DC_REPORT_SIZE == sizeof(buf));
    CHECK(!memcmp(buf, init, sizeof(init)));
    static const struct {
        int milli;
        bool fahrenheit;
        unsigned alarm;
        uint8_t expected[64];
    } vectors[] = {
        {INT_MIN, false, 90, {16, 19, 1}},
        {0, false, 0, {16, 19, 1, 0, 0, 0, 1}},
        {9499, false, 90, {16, 19, 1, 0, 0, 9, 0}},
        {9500, false, 90, {16, 19, 1, 0, 1, 0, 0}},
        {89999, false, 90, {16, 19, 1, 0, 9, 0, 0}},
        {90000, false, 90, {16, 19, 1, 0, 9, 0, 1}},
        {99500, false, 100, {16, 19, 1, 1, 0, 0, 0}},
        {INT_MAX, false, 199, {16, 19, 1, 1, 9, 9, 1}},
        {-5000, true, 90, {16, 35, 1, 0, 3, 2, 0}},
        {37500, true, 38, {16, 35, 1, 1, 0, 0, 0}},
        {47500, true, 45, {16, 35, 1, 1, 1, 8, 1}},
        {90000, true, 90, {16, 35, 1, 1, 9, 4, 1}},
        {100000, true, 105, {16, 35, 1, 2, 1, 2, 0}},
        {INT_MAX, true, 199, {16, 35, 1, 3, 9, 0, 1}}
    };
    for (size_t i = 0; i < sizeof(vectors) / sizeof(vectors[0]); ++i) {
        memset(buf, 0xcc, sizeof(buf));
        dc_temp_report(buf, DC_DIGITAL, vectors[i].milli, vectors[i].fahrenheit, vectors[i].alarm);
        CHECK(!memcmp(buf, vectors[i].expected, sizeof(buf)));
    }
    const uint8_t ag[64] = {16, 19, 0, 4, 8, 1};
    CHECK(!dc_init_report(buf, DC_AG_TWO_DIGIT));
    dc_temp_report(buf, DC_AG_TWO_DIGIT, 47500, false, 47);
    CHECK(!memcmp(buf, ag, sizeof(buf)));
    dc_temp_report(buf, DC_AG_TWO_DIGIT, 110000, false, 120);
    CHECK(buf[3] == 9 && buf[4] == 9 && !buf[5]);
}

static void decode(void)
{
    int mc;
    CHECK(dc_decode_amd(0x17, "AMD Ryzen 5 1600X Six-Core Processor", 76u << 24, &mc) && mc == 56000);
    CHECK(dc_decode_amd(0x17, "  AMD Ryzen 7 1700X ", 65u << 24, &mc) && mc == 45000);
    CHECK(dc_decode_amd(0x17, "1800X", 65u << 24, &mc) && mc == 45000);
    CHECK(dc_decode_amd(0x17, "AMD Ryzen 7 2700X", 65u << 24, &mc) && mc == 55000);
    CHECK(dc_decode_amd(0x17, "AMD Ryzen Threadripper 1950X", 65u << 24, &mc) && mc == 38000);
    CHECK(dc_decode_amd(0x17, "1700X3D", 65u << 24, &mc) && mc == 65000);
    CHECK(dc_decode_amd(0x19, "1700X", 65u << 24, &mc) && mc == 65000);
    CHECK(dc_decode_amd(0x1a, NULL, 381u << 21, &mc) && mc == 47625);
    CHECK(dc_decode_amd(0x19, NULL, 0x62080000, &mc) && mc == 49000);
    CHECK(dc_decode_amd(0x19, NULL, 0x62030000, &mc) && mc == 49000);
    CHECK(dc_decode_amd(0x19, NULL, 0x620b0000, &mc) && mc == 49000);
    CHECK(dc_decode_amd(0x17, "1800X", 0x620b0000, &mc) && mc == 29000);
    CHECK(dc_decode_amd(0x19, NULL, 0x62020000, &mc) && mc == 98000);
    CHECK(!dc_decode_amd(0x18, NULL, 0x62020000, &mc));
    CHECK(!dc_decode_amd(0x19, NULL, 0, &mc));
    CHECK(!dc_decode_amd(0x19, NULL, 126u << 24, &mc));
    CHECK(!dc_decode_amd(0x19, NULL, UINT32_MAX, &mc));
    CHECK(!dc_decode_amd(0x19, NULL, UINT64_C(0x133000000), &mc));
    CHECK(!dc_decode_amd(0x19, NULL, 0x01080000, &mc));
    CHECK(!dc_decode_amd(0x19, NULL, 0x62020000, NULL));
    CHECK(mc == 98000);
    CHECK(dc_decode_intel(0x802d0000, 100u << 16, &mc) && mc == 55000);
    CHECK(dc_decode_intel(0x80000000, 105u << 16, &mc) && mc == 105000);
    CHECK(dc_decode_intel(0x80850000, 0x05640000, &mc) && mc == 95000);
    CHECK(!dc_decode_intel(0x002d0000, 100u << 16, &mc));
    CHECK(!dc_decode_intel(0x807f0000, 100u << 16, &mc));
    CHECK(!dc_decode_intel(0x80000000, 0, &mc));
    CHECK(!dc_decode_intel(UINT64_MAX, UINT64_MAX, &mc));
    CHECK(!dc_decode_intel(0x80000000, 100u << 16, NULL));
    CHECK(mc == 95000);
}

static void hwmon(void)
{
    int mc;
    CHECK(dc_hwmon_parse("  48125\r\n", &mc) && mc == 48125);
    CHECK(dc_hwmon_parse("+0", &mc) && !mc);
    CHECK(dc_hwmon_parse("-125\n", &mc) && mc == -125);
    CHECK(!dc_hwmon_parse("", &mc));
    CHECK(!dc_hwmon_parse(" \n", &mc));
    CHECK(!dc_hwmon_parse("-", &mc));
    CHECK(!dc_hwmon_parse("42.5", &mc));
    CHECK(!dc_hwmon_parse("42000 C", &mc));
    CHECK(!dc_hwmon_parse("99999999999999999", &mc));
    CHECK(!dc_hwmon_parse(NULL, &mc));
    CHECK(!dc_hwmon_parse("12000", NULL));
    CHECK(mc == -125);
    /* CPU temperature sanity bounds filter out faulty sensor readouts. */
    CHECK(dc_hwmon_parse_cpu("47500\n", &mc) && mc == 47500);
    CHECK(dc_hwmon_parse_cpu("0\n", &mc) && mc == 0);
    CHECK(!dc_hwmon_parse_cpu("-128000\n", &mc));
    CHECK(!dc_hwmon_parse_cpu("255000\n", &mc));
    CHECK(mc == 0);

    int pkg = dc_hwmon_score("coretemp", "Package id 0");
    CHECK(dc_hwmon_score("zenpower", "Tdie") > dc_hwmon_score("k10temp", "Tctl"));
    CHECK(dc_hwmon_score("zenpower", "Tctl") > pkg);
    CHECK(dc_hwmon_score("k10temp", "Tdie") > pkg);
    CHECK(pkg > dc_hwmon_score("coretemp", "Package id 1"));
    CHECK(pkg > dc_hwmon_score("coretemp", "Core 0"));
    CHECK(pkg > dc_hwmon_score("x86_pkg_temp", NULL));
    CHECK(dc_hwmon_score("x86_pkg_temp", "") > dc_thermal_zone_score("x86_pkg_temp"));
    CHECK(dc_thermal_zone_score("x86_pkg_temp") > dc_hwmon_score("acpitz", ""));
    CHECK(dc_hwmon_score("acpitz", "") > dc_thermal_zone_score("acpitz"));
    CHECK(dc_thermal_zone_score("acpitz") > 0);
    CHECK(!dc_thermal_zone_score("iwlwifi_1"));
    CHECK(!dc_hwmon_score("nvme", "Tdie"));
    CHECK(!dc_hwmon_score("k10temp", "Tccd1"));
}

#define PARSE(...) dc_parse_args(&cfg, (int)(sizeof((char *[]){__VA_ARGS__}) / \
                                  sizeof(char *)), (char *[]){__VA_ARGS__})
static void cli(void)
{
    struct dc_config cfg;
    CHECK(!PARSE("app"));
    CHECK(cfg.interval_ms == 2000 && cfg.alarm_c == 90 && cfg.command == DC_RUN);
    CHECK(cfg.family == DC_FAMILY_AUTO && !cfg.fahrenheit && !cfg.hwmon && !cfg.pid);
    CHECK(!PARSE("app", "--once", "--interval", "500", "--alarm", "0", "--fahrenheit",
                 "--pid", "0X0004", "--hwmon", "/a file"));
    CHECK(cfg.command == DC_ONCE && cfg.interval_ms == 500 && !cfg.alarm_c);
    CHECK(cfg.fahrenheit && cfg.pid == 4 && !strcmp(cfg.hwmon, "/a file"));
    CHECK(!PARSE("app", "--alarm", "199", "--pid", "0008", "--interval", "60000"));
    CHECK(cfg.alarm_c == 199 && cfg.pid == 8 && cfg.interval_ms == 60000);
    CHECK(!PARSE("app", "-F", "--pid", "0001") && cfg.fahrenheit && cfg.pid == 1);
    CHECK(!PARSE("app", "--probe") && cfg.command == DC_PROBE);
    CHECK(!PARSE("app", "--list-devices") && cfg.command == DC_LIST);
    CHECK(!PARSE("app", "--status") && cfg.command == DC_STATUS);
    CHECK(!PARSE("app", "--stop") && cfg.command == DC_STOP);
    CHECK(!PARSE("app", "--self-test") && cfg.command == DC_SELF_TEST);
    CHECK(!PARSE("app", "--version") && cfg.command == DC_SHOW_VERSION);
    CHECK(!PARSE("app", "-V") && cfg.command == DC_SHOW_VERSION);
    CHECK(!PARSE("app", "--help") && cfg.command == DC_HELP);
    CHECK(!PARSE("app", "-h") && cfg.command == DC_HELP);
    CHECK(!PARSE("app", "--ag-2digit") && cfg.family == DC_AG_TWO_DIGIT && cfg.pid == 8);
    CHECK(PARSE("app", "--ag-2digit", "--fahrenheit"));
    CHECK(PARSE("app", "--pid", "0008", "--fahrenheit"));
    CHECK(PARSE("app", "--pid", "0008", "-F"));
    CHECK(PARSE("app", "--pid", "0004", "--ag-2digit"));
    CHECK(PARSE("app", "--pid", "0009"));
    CHECK(PARSE("app", "--pid", "0010"));
    CHECK(PARSE("app", "--interval", "499"));
    CHECK(PARSE("app", "--interval", "60001"));
    CHECK(PARSE("app", "--interval", "4294969296"));
    CHECK(PARSE("app", "--interval", "500ms"));
    CHECK(PARSE("app", "--interval"));
    CHECK(PARSE("app", "--alarm", "-1"));
    CHECK(PARSE("app", "--alarm", "200"));
    CHECK(PARSE("app", "--alarm", ""));
    CHECK(PARSE("app", "--alarm"));
    CHECK(PARSE("app", "--pid", "0x"));
    CHECK(PARSE("app", "--pid", "10004"));
    CHECK(PARSE("app", "--pid", "0005"));
    CHECK(PARSE("app", "--pid", "0"));
    CHECK(PARSE("app", "--pid", "foo"));
    CHECK(PARSE("app", "--hwmon", "--once"));
    CHECK(PARSE("app", "--hwmon"));
    CHECK(PARSE("app", "--stop", "--once"));
    CHECK(PARSE("app", "--bad"));
}

int main(void)
{
    devices();
    reports();
    decode();
    hwmon();
    cli();
    CHECK(!dc_self_test());
    printf("%u core checks passed\n", checks);
    return 0;
}
