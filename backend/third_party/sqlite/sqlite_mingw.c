#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>

/* MinGW.org GCC 6.3.0 winbase.h omits GetTickCount64 declaration */
static ULONGLONG WINAPI sos_mingw_GetTickCount64(void) {
    typedef ULONGLONG (WINAPI *PFN_GTC64)(void);
    static PFN_GTC64 pfn = NULL;
    static int checked = 0;
    if (!checked) {
        HMODULE hK32 = GetModuleHandleA("kernel32.dll");
        if (hK32) {
            pfn = (PFN_GTC64)(void *)GetProcAddress(hK32, "GetTickCount64");
        }
        checked = 1;
    }
    if (pfn) {
        return pfn();
    }
    return (ULONGLONG)GetTickCount();
}
#define GetTickCount64 sos_mingw_GetTickCount64
#endif

#include "sqlite3.c"
