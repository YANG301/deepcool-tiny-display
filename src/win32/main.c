/* SPDX-License-Identifier: MIT */
#include "win.h"

static const WCHAR mutex_name[] = L"Local\\LightCoolerTemperatureOnly";
static const WCHAR stop_name[] = L"Local\\LightCoolerTemperatureStop";

static DWORD request_stop(void)
{
    HANDLE stop = OpenEventW(EVENT_MODIFY_STATE, FALSE, stop_name);
    if (!stop) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : error;
    }
    DWORD result = SetEvent(stop) ? ERROR_SUCCESS : GetLastError();
    CloseHandle(stop);
    return result;
}

static void publish(STATUS *status, LONG state, DWORD error, int milli)
{
    if (error && (status->state != state || status->error != error))
        print_failure(state, error);
    status->error = error;
    if (state == ST_OK) {
        status->temperatureMilli = (DWORD)milli;
        ++status->sent;
        status->updatedTick = GetTickCount64();
    }
    InterlockedExchange(&status->state, state);
}

static DWORD run(const struct dc_config *cfg, HANDLE stop, STATUS *status)
{
    struct sensor sensor = {0};
    struct cooler cooler = {0};
    if (!detect_cpu(&sensor)) {
        publish(status, ST_CPU, ERROR_NOT_SUPPORTED, 0);
        return ERROR_NOT_SUPPORTED;
    }
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    DWORD error = 0;
    while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
        int milli = 0;
        DWORD delay = cfg->interval_ms;
        if (!sensor.driver && (error = sensor_open(&sensor)) != 0) {
            publish(status, ST_DRIVER, error, 0);
            delay = 30000;
        } else if ((error = sensor_read(&sensor, &milli)) != 0) {
            publish(status, ST_SENSOR, error, 0);
            sensor_close(&sensor);
            cooler_close(&cooler);
            delay = 5000;
        } else {
            error = cooler_send(&cooler, cfg, stop, milli);
            publish(status, error ? ST_COOLER : ST_OK, error, milli);
            if (error)
                delay = 5000;
        }
        if (cfg->command == DC_ONCE || WaitForSingleObject(stop, delay) != WAIT_TIMEOUT)
            break;
    }
    cooler_close(&cooler);
    sensor_close(&sensor);
    return cfg->command == DC_ONCE ? error : ERROR_SUCCESS;
}

static DWORD worker(const struct dc_config *cfg)
{
    HANDLE mutex = CreateMutexW(NULL, FALSE, mutex_name);
    DWORD error = GetLastError();
    if (!mutex)
        return error;
    if (error == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return cfg->command == DC_ONCE ? ERROR_BUSY : ERROR_SUCCESS;
    }
    HANDLE stop = CreateEventW(NULL, TRUE, FALSE, stop_name);
    if (!stop) {
        error = GetLastError();
        CloseHandle(mutex);
        return error;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        ResetEvent(stop);
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
                                        0, sizeof(STATUS), STATUS_MAPPING);
    STATUS *status = mapping ? MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(STATUS)) : NULL;
    if (status) {
        *status = (STATUS){0};
        error = run(cfg, stop, status);
        UnmapViewOfFile(status);
    } else {
        error = GetLastError();
    }
    if (mapping)
        CloseHandle(mapping);
    CloseHandle(stop);
    CloseHandle(mutex);
    return error;
}

static DWORD self_test(void)
{
    DWORD code = (DWORD)dc_self_test();
    void *bytes;
    DWORD size;
    struct sensor sensor = {0};
    if (!code && (embedded_module(&bytes, &size) || size != 9300))
        code = 7;
    if (!code && !detect_cpu(&sensor))
        code = 8;
    print_text(code ? "Self-test failed\n" : "Self-test passed\n");
    return code;
}

static DWORD dispatch(int argc, char **argv)
{
    struct dc_config cfg;
    const char *error = dc_parse_args(&cfg, argc, argv);
    if (error || cfg.hwmon) {
        print_text(error ? error : "--hwmon is available on Linux only");
        print_text("\n");
        return ERROR_INVALID_PARAMETER;
    }
    switch (cfg.command) {
    case DC_HELP: print_text(dc_usage); return 0;
    case DC_SHOW_VERSION: print_text(DC_NAME " " DC_APP_VERSION "\n"); return 0;
    case DC_SELF_TEST: return self_test();
    case DC_LIST: return list_devices(cfg.pid);
    case DC_STATUS: return show_status();
    case DC_STOP: return request_stop();
    case DC_PROBE: return probe();
    default: return worker(&cfg);
    }
}

void EntryPoint(void)
{
    /* Only ASCII switches and numbers are accepted on Windows. Skip the
     * Unicode executable path intact, including any quoted whitespace. */
    const WCHAR *p = GetCommandLineW();
    bool quoted = false;
    while (*p && (quoted || (*p != L' ' && *p != L'\t'))) {
        if (*p == L'"')
            quoted = !quoted;
        ++p;
    }
    char args[1024], *argv[64] = {DC_NAME};
    int argc = 1;
    size_t used = 0;
    while (*p) {
        while (*p == L' ' || *p == L'\t')
            ++p;
        if (!*p)
            break;
        if (argc == 64 || used == sizeof(args))
            ExitProcess(ERROR_INVALID_PARAMETER);
        argv[argc++] = args + used;
        while (*p && (quoted || (*p != L' ' && *p != L'\t'))) {
            if (*p == L'"')
                quoted = !quoted;
            else if (*p > 127 || used >= sizeof(args) - 1)
                ExitProcess(ERROR_INVALID_PARAMETER);
            else
                args[used++] = (char)*p;
            ++p;
        }
        if (quoted)
            ExitProcess(ERROR_INVALID_PARAMETER);
        args[used++] = '\0';
    }
    ExitProcess(dispatch(argc, argv));
}
