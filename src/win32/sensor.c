/* SPDX-License-Identifier: MIT */
#include "win.h"
#include "cpu_decode.h"
#include <cpuid.h>
#include <string.h>

/* PawnIO user-mode interface. Each call takes one 64-bit input cell and
 * returns exactly one 64-bit cell. The driver validates the signed module. */
#define PAWN_LOAD    0xa1b22084u
#define PAWN_EXECUTE 0xa1b22104u

bool detect_cpu(struct sensor *s)
{
    unsigned a, b, c, d;
    if (!__get_cpuid(0, &a, &b, &c, &d))
        return false;
    s->intel = b == 0x756e6547 && d == 0x49656e69 && c == 0x6c65746e;
    bool amd = b == 0x68747541 && d == 0x69746e65 && c == 0x444d4163;
    if ((!amd && !s->intel) || !__get_cpuid(1, &a, &b, &c, &d))
        return false;
    s->family = (a >> 8) & 15;
    if (s->family == 15)
        s->family += (a >> 20) & 255;
    if (s->intel)
        return s->family == 6;
    if (!dc_amd_family(s->family))
        return false;

    if (s->family == 0x17 && __get_cpuid_max(0x80000000u, NULL) >= 0x80000004u) {
        for (unsigned i = 0; i < 3; ++i) {
            unsigned words[4];
            __cpuid(0x80000002u + i, words[0], words[1], words[2], words[3]);
            memcpy(s->brand + i * 16, words, 16);
        }
        s->brand[48] = 0;
    }
    return true;
}

DWORD embedded_module(void **bytes, DWORD *size)
{
    HRSRC res = FindResourceW(NULL, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!res)
        return ERROR_RESOURCE_DATA_NOT_FOUND;
    HGLOBAL data = LoadResource(NULL, res);
    *size = SizeofResource(NULL, res);
    *bytes = data ? LockResource(data) : NULL;
    return *size && *bytes ? ERROR_SUCCESS : ERROR_RESOURCE_DATA_NOT_FOUND;
}

static DWORD read_intel_module(void **bytes, DWORD *size)
{
    WCHAR path[MAX_PATH];
    DWORD error = sibling_path(path, L"IntelMSR.bin");
    if (error)
        return error;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND ? ERROR_MOD_NOT_FOUND : error;
    }
    LARGE_INTEGER length;
    if (!GetFileSizeEx(file, &length))
        error = GetLastError();
    else if (length.QuadPart <= 0 || length.QuadPart > 1024 * 1024)
        error = ERROR_BAD_LENGTH;
    else {
        DWORD got;
        *size = length.LowPart;
        *bytes = HeapAlloc(GetProcessHeap(), 0, *size);
        if (!*bytes)
            error = ERROR_NOT_ENOUGH_MEMORY;
        else if (!ReadFile(file, *bytes, *size, &got, NULL))
            error = GetLastError();
        else if (got != *size)
            error = ERROR_HANDLE_EOF;
    }
    CloseHandle(file);
    return error;
}

void sensor_close(struct sensor *s)
{
    if (s->driver)
        CloseHandle(s->driver);
    if (s->pci)
        CloseHandle(s->pci);
    s->driver = NULL;
    s->pci = NULL;
}

DWORD sensor_open(struct sensor *s)
{
    void *bytes = NULL;
    DWORD size = 0, returned;
    DWORD error = s->intel ? read_intel_module(&bytes, &size)
                           : embedded_module(&bytes, &size);
    if (!error) {
        s->driver = CreateFileW(L"\\\\?\\GLOBALROOT\\Device\\PawnIO",
            GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
            NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (s->driver == INVALID_HANDLE_VALUE) {
            error = GetLastError();
            s->driver = NULL;
        } else if (!DeviceIoControl(s->driver, PAWN_LOAD, bytes, size,
                                    NULL, 0, &returned, NULL)) {
            error = GetLastError();
        }
    }
    if (s->intel && bytes)
        HeapFree(GetProcessHeap(), 0, bytes);
    if (!error && !s->intel) {
        s->pci = CreateMutexW(NULL, FALSE, L"Global\\Access_PCI");
        if (!s->pci && GetLastError() == ERROR_ACCESS_DENIED)
            s->pci = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, L"Global\\Access_PCI");
        if (!s->pci)
            error = GetLastError();
    }
    if (error)
        sensor_close(s);
    return error;
}

static DWORD read_register(struct sensor *s, unsigned reg, uint64_t *result)
{
    struct {
        char name[32];
        uint64_t address;
    } request = {{0}, reg};
    if (s->intel)
        memcpy(request.name, "ioctl_read_msr", sizeof("ioctl_read_msr"));
    else
        memcpy(request.name, "ioctl_read_smn", sizeof("ioctl_read_smn"));
    DWORD returned;
    if (!DeviceIoControl(s->driver, PAWN_EXECUTE, &request, sizeof(request),
                         result, sizeof(*result), &returned, NULL))
        return GetLastError();
    return returned == sizeof(*result) ? ERROR_SUCCESS : ERROR_INVALID_DATA;
}

DWORD sensor_read(struct sensor *s, int *milli)
{
    uint64_t value, target;
    if (s->intel) {
        /* Read the target and distance on the same logical processor. */
        DWORD_PTR mask, system_mask;
        if (!GetProcessAffinityMask(GetCurrentProcess(), &mask, &system_mask))
            return GetLastError();
        DWORD_PTR previous = SetThreadAffinityMask(GetCurrentThread(), mask & -mask);
        if (!previous)
            return GetLastError();
        DWORD error = read_register(s, DC_INTEL_TARGET, &target);
        if (!error)
            error = read_register(s, DC_INTEL_STATUS, &value);
        if (!SetThreadAffinityMask(GetCurrentThread(), previous) && !error)
            error = GetLastError();
        if (error)
            return error;
        return dc_decode_intel(value, target, milli) ? ERROR_SUCCESS : ERROR_INVALID_DATA;
    }

    /* The SMN selector and data port are shared with other monitors. */
    DWORD wait = WaitForSingleObject(s->pci, 500);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
        return wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError();
    DWORD error = read_register(s, DC_AMD_TEMP, &value);
    if (!ReleaseMutex(s->pci) && !error)
        error = GetLastError();
    if (error)
        return error;
    return dc_decode_amd(s->family, s->brand, value, milli) ? ERROR_SUCCESS : ERROR_INVALID_DATA;
}
