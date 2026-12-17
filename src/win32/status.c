/* SPDX-License-Identifier: MIT */
#include "win.h"

DWORD sibling_path(WCHAR path[MAX_PATH], const WCHAR *name)
{
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return ERROR_FILENAME_EXCED_RANGE;
    while (n && path[n - 1] != L'\\')
        --n;
    if (!n || n + lstrlenW(name) >= MAX_PATH)
        return ERROR_FILENAME_EXCED_RANGE;
    lstrcpyW(path + n, name);
    return ERROR_SUCCESS;
}

static HANDLE acquire_stdout(bool *attached)
{
    *attached = false;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE || GetFileType(out) == FILE_TYPE_UNKNOWN) {
        if (!AttachConsole(ATTACH_PARENT_PROCESS))
            return NULL;
        *attached = true;
        out = GetStdHandle(STD_OUTPUT_HANDLE);
        if (!out || out == INVALID_HANDLE_VALUE || GetFileType(out) == FILE_TYPE_UNKNOWN) {
            FreeConsole();
            *attached = false;
            return NULL;
        }
    }
    return out;
}

static bool write_all(HANDLE out, const char *data, DWORD len)
{
    DWORD off = 0;
    while (off < len) {
        DWORD written = 0;
        if (!WriteFile(out, data + off, len - off, &written, NULL) || !written)
            return false;
        off += written;
    }
    return true;
}

void print_text(const char *text)
{
    bool attached = false;
    HANDLE out = acquire_stdout(&attached);
    if (!out)
        return;
    (void)write_all(out, text, (DWORD)lstrlenA(text));
    if (attached)
        FreeConsole();
}

bool print_wide(const WCHAR *text)
{
    bool attached = false;
    HANDLE out = acquire_stdout(&attached);
    if (!out)
        return false;
    bool ok = false;
    DWORD wlen = (DWORD)lstrlenW(text);
    if (GetFileType(out) == FILE_TYPE_CHAR) {
        DWORD written = 0;
        ok = WriteConsoleW(out, text, wlen, &written, NULL) && written == wlen;
    }
    if (!ok) {
        int needed = WideCharToMultiByte(CP_UTF8, 0, text, (int)wlen, NULL, 0, NULL, NULL);
        if (needed > 0) {
            char *utf8 = HeapAlloc(GetProcessHeap(), 0, (SIZE_T)needed);
            if (utf8) {
                if (WideCharToMultiByte(CP_UTF8, 0, text, (int)wlen, utf8, needed, NULL, NULL) == needed)
                    ok = write_all(out, utf8, (DWORD)needed);
                HeapFree(GetProcessHeap(), 0, utf8);
            }
        }
    }
    if (attached)
        FreeConsole();
    return ok;
}

void print_failure(LONG state, DWORD error)
{
    if (state == ST_DRIVER && error == ERROR_MOD_NOT_FOUND)
        print_text("Intel CPU detected. Place the official signed PawnIO IntelMSR.bin next to the executable.\n");
    else if (state == ST_DRIVER)
        print_text("Check the PawnIO driver, signed module and administrator permissions.\n");
    else if (state == ST_CPU)
        print_text("Unsupported CPU. Expected AMD 17h/19h/1Ah or Intel Family 6.\n");
    else if (state == ST_COOLER)
        print_text("Cannot write to the display. Check USB and --list-devices.\n");
    else if (state == ST_SENSOR)
        print_text("CPU temperature read failed.\n");
}

static WCHAR *append(WCHAR *p, const WCHAR *text)
{
    while (*text)
        *p++ = *text++;
    *p = 0;
    return p;
}

static WCHAR *number(WCHAR *p, DWORD value)
{
    WCHAR digits[10];
    unsigned count = 0;
    do {
        digits[count++] = (WCHAR)(L'0' + value % 10);
        value /= 10;
    } while (value);
    while (count)
        *p++ = digits[--count];
    *p = 0;
    return p;
}

static void status_text(const STATUS *s, WCHAR buffer[512])
{
    static const WCHAR *const names[] = {
        L"正在初始化", L"正在显示 CPU 温度", L"等待 PawnIO 温度驱动（需要管理员权限）",
        L"温度读取失败", L"散热器未连接，正在重试", L"不支持这颗 CPU",
        L"温度读取成功（本次检测未发送 USB）"
    };
    WCHAR *p = append(buffer, L"轻量温度 · DeepCool DIGITAL\r\n");
    if (!s) {
        append(p, L"程序未运行。\r\n登录自启需要温度驱动就绪。\r\n");
        return;
    }
    DWORD state = (DWORD)s->state;
    if (state == ST_DRIVER && s->error == ERROR_MOD_NOT_FOUND)
        p = append(p, L"请将 PawnIO 官方签名模块 IntelMSR.bin 放在程序同级目录。");
    else
        p = append(p, state <= ST_PROBE ? names[state] : L"未知状态");
    p = append(p, L"\r\n");
    if (state == ST_OK || state == ST_PROBE) {
        p = append(p, L"CPU 温度：");
        p = number(p, s->temperatureMilli / 1000);
        p = append(p, L".");
        p = number(p, s->temperatureMilli % 1000 / 100);
        p = append(p, L" °C\r\n");
        if (state == ST_OK) {
            p = append(p, L"成功发送：");
            p = number(p, s->sent);
            p = append(p, L" 次\r\n");
        }
    }
    if (s->error) {
        p = append(p, L"Windows 错误代码：");
        p = number(p, s->error);
        p = append(p, L"\r\n");
    }
}

DWORD show_status(void)
{
    HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, STATUS_MAPPING);
    const STATUS *s = mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(*s)) : NULL;
    WCHAR text[512];
    status_text(s, text);
    if (s)
        UnmapViewOfFile(s);
    if (mapping)
        CloseHandle(mapping);

    /* Print to console or redirected pipe when invoked from CLI/scripts;
     * open the classic dialog when launched without a console (e.g. ToolBox). */
    if (print_wide(text))
        return 0;

    HMODULE user = LoadLibraryW(L"user32.dll");
    if (!user)
        return GetLastError();
    union {
        FARPROC proc;
        int (WINAPI *message)(HWND, LPCWSTR, LPCWSTR, UINT);
    } fn;
    fn.proc = GetProcAddress(user, "MessageBoxW");
    if (fn.message)
        fn.message(NULL, text, L"轻量温度", MB_ICONINFORMATION);
    FreeLibrary(user);
    return fn.message ? 0 : ERROR_PROC_NOT_FOUND;
}

DWORD probe(void)
{
    struct sensor sensor = {0};
    STATUS s = {0};
    int milli;
    if (!detect_cpu(&sensor)) {
        s.state = ST_CPU;
        s.error = ERROR_NOT_SUPPORTED;
    } else if ((s.error = sensor_open(&sensor)) != 0) {
        s.state = ST_DRIVER;
    } else if ((s.error = sensor_read(&sensor, &milli)) != 0) {
        s.state = ST_SENSOR;
    } else {
        s.state = ST_PROBE;
        s.temperatureMilli = (DWORD)milli;
    }
    sensor_close(&sensor);

    WCHAR path[MAX_PATH], text[513];
    text[0] = 0xfeff;
    status_text(&s, text + 1);
    (void)print_wide(text + 1);
    if (s.error)
        print_failure(s.state, s.error);

    /* Preserve ToolBox UTF-16LE report file beside the executable when writable. */
    if (sibling_path(path, L"检测结果.txt") == ERROR_SUCCESS) {
        HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) {
            DWORD size = (DWORD)lstrlenW(text) * sizeof(WCHAR), written;
            (void)WriteFile(file, text, size, &written, NULL);
            CloseHandle(file);
        }
    }
    return s.error;
}
