/* SPDX-License-Identifier: MIT */
#include "win.h"
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <hidpi.h>

static void print_device(const struct dc_device *d)
{
    char id[] = "  3633:0000  ";
    for (int i = 0; i < 4; ++i)
        id[10 - i] = "0123456789abcdef"[(d->pid >> (4 * i)) & 15];
    print_text(id);
    print_text(d->name);
    print_text("\n");
}

void cooler_close(struct cooler *c)
{
    if (c->device)
        CloseHandle(c->device);
    if (c->done)
        CloseHandle(c->done);
    c->device = NULL;
    c->done = NULL;
    c->family = DC_FAMILY_AUTO;
}

static DWORD write_report(struct cooler *c, HANDLE stop, const uint8_t *report)
{
    OVERLAPPED io = {0};
    DWORD count = 0;
    io.hEvent = c->done;
    ResetEvent(c->done);
    if (!WriteFile(c->device, report, DC_REPORT_SIZE, &count, &io)) {
        DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING)
            return error;
        HANDLE events[] = {c->done, stop};
        DWORD wait = WaitForMultipleObjects(2, events, FALSE, 750);
        if (wait != WAIT_OBJECT_0) {
            error = wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : ERROR_OPERATION_ABORTED;
            CancelIoEx(c->device, &io);
            /* The OVERLAPPED and caller's buffer must survive cancellation. */
            GetOverlappedResult(c->device, &io, &count, TRUE);
            return error;
        }
        if (!GetOverlappedResult(c->device, &io, &count, FALSE))
            return GetLastError();
    }
    return count == DC_REPORT_SIZE ? ERROR_SUCCESS : ERROR_WRITE_FAULT;
}

static const struct dc_device *identify(HANDLE handle, unsigned filter)
{
    HIDD_ATTRIBUTES attr = {0};
    attr.Size = sizeof(attr);
    if (!HidD_GetAttributes(handle, &attr))
        return NULL;
    const struct dc_device *d = dc_match(attr.VendorID, attr.ProductID, filter);
    if (!d)
        return NULL;
    PHIDP_PREPARSED_DATA data;
    HIDP_CAPS caps;
    if (!HidD_GetPreparsedData(handle, &data))
        return NULL;
    NTSTATUS status = HidP_GetCaps(data, &caps);
    HidD_FreePreparsedData(data);
    if (status != HIDP_STATUS_SUCCESS || caps.OutputReportByteLength != DC_REPORT_SIZE)
        return NULL;

    WCHAR name[128] = {0};
    char product[128] = {0};
    if (HidD_GetProductString(handle, name, sizeof(name))) {
        for (size_t i = 0; i < sizeof(product) - 1 && name[i]; ++i)
            product[i] = name[i] < 128 ? (char)name[i] : '?';
    }
    return dc_product_compatible(d, product) ? d : NULL;
}

static bool vendor_path(const WCHAR *path)
{
    /* Cheap prefilter only. Verify actual IDs and output size on the handle. */
    for (int left = lstrlenW(path); left >= 8; --left, ++path)
        if (CompareStringOrdinal(path, 8, L"vid_3633", 8, TRUE) == CSTR_EQUAL)
            return true;
    return false;
}

/* A NULL cooler enumerates without requesting write access. */
static DWORD enumerate(struct cooler *c, const struct dc_config *cfg, unsigned filter)
{
    GUID guid;
    ULONG count;
    HidD_GetHidGuid(&guid);
    if (CM_Get_Device_Interface_List_SizeW(&count, &guid, NULL,
            CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS ||
        count < 2 || count > 1048576)
        return ERROR_NOT_FOUND;
    WCHAR *paths = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, count * sizeof(WCHAR));
    if (!paths)
        return ERROR_NOT_ENOUGH_MEMORY;
    CONFIGRET cr = CM_Get_Device_Interface_ListW(&guid, NULL, paths, count,
                                                 CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
    if (cr != CR_SUCCESS) {
        HeapFree(GetProcessHeap(), 0, paths);
        return ERROR_RETRY;
    }
    DWORD error = ERROR_NOT_FOUND;
    for (WCHAR *p = paths; *p; p += lstrlenW(p) + 1) {
        if (!vendor_path(p))
            continue;
        HANDLE h = CreateFileW(p, c ? GENERIC_READ | GENERIC_WRITE : 0,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            if (error)
                error = GetLastError();
            continue;
        }
        const struct dc_device *d = identify(h, filter);
        if (d && c && cfg) {
            enum dc_family fam = dc_device_family(d, cfg->family);
            if (fam == DC_AG_TWO_DIGIT && cfg->fahrenheit) {
                error = ERROR_NOT_SUPPORTED;
                CloseHandle(h);
                continue;
            }
            c->device = h;
            c->family = fam;
            c->done = CreateEventW(NULL, TRUE, FALSE, NULL);
            error = c->done ? ERROR_SUCCESS : GetLastError();
            if (error)
                cooler_close(c);
            break;
        }
        if (d) {
            print_device(d);
            error = ERROR_SUCCESS;
        }
        CloseHandle(h);
    }
    HeapFree(GetProcessHeap(), 0, paths);
    return error;
}

DWORD list_devices(unsigned filter)
{
    print_text("Supported USB IDs\n");
    for (size_t i = 0; i < dc_device_count; ++i)
        print_device(&dc_devices[i]);
    print_text("Attached displays\n");
    DWORD error = enumerate(NULL, NULL, filter);
    if (error == ERROR_NOT_FOUND) {
        print_text("  none\n");
        return ERROR_SUCCESS;
    }
    return error;
}

DWORD cooler_send(struct cooler *c, const struct dc_config *cfg, HANDLE stop, int milli)
{
    uint8_t report[DC_REPORT_SIZE];
    DWORD error = ERROR_SUCCESS;
    if (!c->device) {
        error = enumerate(c, cfg, cfg->pid);
        if (error)
            return error;
        if (dc_init_report(report, c->family))
            error = write_report(c, stop, report);
    }
    if (!error) {
        dc_temp_report(report, c->family, milli, cfg->fahrenheit, cfg->alarm_c);
        error = write_report(c, stop, report);
    }
    if (error)
        cooler_close(c);
    return error;
}
