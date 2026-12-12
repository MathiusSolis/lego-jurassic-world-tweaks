/* JWDiag: frame-time diagnostics for LEGO Jurassic World (x64, DX11). Temporary tool, not part of the mod.
 * Built as a dinput8.dll proxy (the game imports DINPUT8): DirectInput8Create is forwarded to the system DLL.
 * Hooks IDXGISwapChain::Present (vtable slot 8) to time frames. A watchdog samples the presenting thread and the
 * main thread every ~1 ms while the current frame is older than 25 ms, and logs per long frame its length and the
 * most frequent locations (rip module+offset, then the first exe return addresses found on the stack). */
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>

static FILE *g_log;
static CRITICAL_SECTION g_cs;
static void Log(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    EnterCriticalSection(&g_cs);
    va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
    fputc('\n', g_log); fflush(g_log);
    LeaveCriticalSection(&g_cs);
}

/* ---- dinput8 proxy ---- */
typedef HRESULT (WINAPI *DI8Create)(HINSTANCE, DWORD, REFIID, LPVOID *, LPUNKNOWN);
__declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE h, DWORD v, REFIID r, LPVOID *o, LPUNKNOWN u)
{
    static DI8Create real;
    if (!real) {
        char p[MAX_PATH];
        GetSystemDirectoryA(p, MAX_PATH); strcat(p, "\\dinput8.dll");
        real = (DI8Create)(void *)GetProcAddress(LoadLibraryA(p), "DirectInput8Create");
        if (!real) return E_FAIL;
    }
    return real(h, v, r, o, u);
}

/* ---- frame timing ---- */
typedef HRESULT (STDMETHODCALLTYPE *PresentFn)(IDXGISwapChain *, UINT, UINT);
static PresentFn g_present;
static volatile LONGLONG g_frame_start;
static volatile DWORD g_present_tid, g_main_tid;
static volatile LONG g_frames;
static LARGE_INTEGER g_fq;
static uintptr_t g_text_lo, g_text_hi, g_base;

static HRESULT STDMETHODCALLTYPE HookPresent(IDXGISwapChain *s, UINT si, UINT f)
{
    HRESULT hr = g_present(s, si, f);
    LARGE_INTEGER n; QueryPerformanceCounter(&n);
    g_present_tid = GetCurrentThreadId();
    {
        static LONGLONG sec_start, last; static int cnt; static double mx;
        if (last) { double ft = (double)(n.QuadPart - last) * 1000.0 / g_fq.QuadPart; if (ft > mx) mx = ft; }
        cnt++;
        if (!sec_start) sec_start = n.QuadPart;
        if (n.QuadPart - sec_start >= g_fq.QuadPart) { Log("SEC frames=%d max=%.1f ms", cnt, mx); cnt = 0; mx = 0; sec_start = n.QuadPart; }
        last = n.QuadPart;
    }
    g_frame_start = n.QuadPart;
    InterlockedIncrement(&g_frames);
    return hr;
}

static double MsSince(LONGLONG t) { LARGE_INTEGER n; QueryPerformanceCounter(&n); return (double)(n.QuadPart - t) * 1000.0 / g_fq.QuadPart; }

static int LooksLikeRet(uintptr_t a)
{
    const unsigned char *p = (const unsigned char *)a;
    if (a < g_text_lo + 8 || a >= g_text_hi) return 0;
    return p[-5] == 0xE8 || (p[-6] == 0xFF && (p[-5] & 0x38) == 0x10) || (p[-2] == 0xFF && (p[-1] & 0x38) == 0x10) ||
           (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10) || (p[-7] == 0xFF && (p[-6] & 0x38) == 0x10);
}

typedef struct { char key[220]; int n; } Loc;
typedef struct { Loc locs[96]; int nloc, samples; } Set;

static void Where(uintptr_t a, char *out, size_t n)
{
    HMODULE m = NULL; char name[MAX_PATH] = "?", *s;
    if (a >= g_text_lo && a < g_text_hi) { snprintf(out, n, "exe+%llx", (unsigned long long)(a - g_base)); return; }
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m) && m) {
        GetModuleFileNameA(m, name, sizeof name); s = strrchr(name, '\\');
        snprintf(out, n, "%s+%llx", s ? s + 1 : name, (unsigned long long)(a - (uintptr_t)m));
    } else snprintf(out, n, "?%llx", (unsigned long long)a);
}

static void Sample(DWORD tid, Set *set)
{
    HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
    CONTEXT c; uintptr_t rip = 0, rets[6]; int nr = 0, ok = 0;
    if (!th) return;
    c.ContextFlags = CONTEXT_CONTROL;
    if (SuspendThread(th) != (DWORD)-1) {
        /* suspended: raw copies only (no loader/heap/CRT) */
        if (GetThreadContext(th, &c)) {
            uintptr_t *sp = (uintptr_t *)c.Rsp; MEMORY_BASIC_INFORMATION mi;
            rip = c.Rip; ok = 1;
            if (VirtualQuery(sp, &mi, sizeof mi) && mi.State == MEM_COMMIT) {
                uintptr_t *end = (uintptr_t *)((char *)mi.BaseAddress + mi.RegionSize);
                for (uintptr_t *q = sp; q < end && q < sp + 8192 && nr < 6; q++)
                    if (*q >= g_text_lo && *q < g_text_hi && LooksLikeRet(*q)) rets[nr++] = *q;
            }
        }
        ResumeThread(th);
    }
    CloseHandle(th);
    if (ok) {
        char w[80], key[220]; int len, i;
        Where(rip, w, sizeof w);
        len = snprintf(key, sizeof key, "%s |", w);
        for (i = 0; i < nr; i++) len += snprintf(key + len, sizeof key - len, " %llx", (unsigned long long)(rets[i] - g_base));
        set->samples++;
        for (i = 0; i < set->nloc && strcmp(set->locs[i].key, key); i++);
        if (i == set->nloc && set->nloc < 96) { strcpy(set->locs[i].key, key); set->locs[i].n = 0; set->nloc++; }
        if (i < set->nloc) set->locs[i].n++;
    }
}

static void Report(const char *who, Set *s)
{
    if (!s->samples) return;
    Log("  %s (%d samples):", who, s->samples);
    for (int k = 0; k < 6; k++) {
        int best = -1;
        for (int i = 0; i < s->nloc; i++) if (s->locs[i].n > 0 && (best < 0 || s->locs[i].n > s->locs[best].n)) best = i;
        if (best < 0) break;
        Log("    %3d  %s", s->locs[best].n, s->locs[best].key);
        s->locs[best].n = -s->locs[best].n;
    }
}

static DWORD WINAPI Watchdog(void *arg)
{
    static Set pres, mainset;
    LONGLONG cur = 0;
    (void)arg;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    for (;;) {
        LONGLONG fs = g_frame_start;
        Sleep(1);
        if (!fs || !g_present_tid) continue;
        if (fs != cur) {
            if (pres.samples || mainset.samples) {
                Log("LONG FRAME %.0f ms (frame %ld)", (double)(fs - cur) * 1000.0 / g_fq.QuadPart, g_frames);
                Report("present thread", &pres);
                if (g_main_tid != g_present_tid) Report("main thread", &mainset);
            }
            cur = fs; memset(&pres, 0, sizeof pres); memset(&mainset, 0, sizeof mainset);
            continue;
        }
        if (MsSince(fs) < 12.0 || pres.samples >= 500) continue;
        Sample(g_present_tid, &pres);
        if (g_main_tid != g_present_tid) Sample(g_main_tid, &mainset);
    }
    return 0;
}

static DWORD WINAPI Init(void *arg)
{
    typedef HRESULT (WINAPI *CreateFn)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *, UINT, UINT,
                                       const DXGI_SWAP_CHAIN_DESC *, IDXGISwapChain **, ID3D11Device **, D3D_FEATURE_LEVEL *,
                                       ID3D11DeviceContext **);
    HMODULE d = LoadLibraryA("d3d11.dll");
    CreateFn create = d ? (CreateFn)(void *)GetProcAddress(d, "D3D11CreateDeviceAndSwapChain") : NULL;
    WNDCLASSA wc = { 0 }; HWND w; DXGI_SWAP_CHAIN_DESC sd = { 0 };
    IDXGISwapChain *sc = NULL; ID3D11Device *dev = NULL; ID3D11DeviceContext *ctx = NULL;
    (void)arg;
    Sleep(3000);
    wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "JWDiagWnd";
    RegisterClassA(&wc);
    w = CreateWindowA("JWDiagWnd", "", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, NULL, NULL, wc.hInstance, NULL);
    sd.BufferCount = 1; sd.BufferDesc.Width = 64; sd.BufferDesc.Height = 64; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = w; sd.SampleDesc.Count = 1; sd.Windowed = TRUE;
    if (!create || FAILED(create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, NULL, &ctx))) {
        Log("D3D11CreateDeviceAndSwapChain failed"); return 0;
    }
    {
        void **slot = &(*(void ***)sc)[8]; DWORD o; void *hook = (void *)HookPresent;
        g_present = (PresentFn)*slot;
        VirtualProtect(slot, sizeof *slot, PAGE_EXECUTE_READWRITE, &o); *slot = hook; VirtualProtect(slot, sizeof *slot, o, &o);
    }
    /* keep the dummy objects alive: releasing could free the shared vtable's owner in some implementations */
    Log("hooks on (Present vtable %p); long frame = 12 ms or more; main tid %lu", (void *)g_present, g_main_tid);
    CloseHandle(CreateThread(NULL, 0, Watchdog, NULL, 0, NULL));
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD r, LPVOID x)
{
    char p[MAX_PATH], *s;
    (void)x;
    if (r != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(inst);
    InitializeCriticalSection(&g_cs);
    QueryPerformanceFrequency(&g_fq);
    g_main_tid = GetCurrentThreadId();
    {
        unsigned char *b = (unsigned char *)GetModuleHandleA(NULL);
        IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
        IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
        g_base = (uintptr_t)b;
        for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++)
            if (!memcmp(sec->Name, ".text", 5)) { g_text_lo = g_base + sec->VirtualAddress; g_text_hi = g_text_lo + sec->Misc.VirtualSize; }
    }
    GetModuleFileNameA(inst, p, MAX_PATH); s = strrchr(p, '\\'); if (s) *s = 0;
    strcat(p, "\\JWDiag.log");
    g_log = fopen(p, "w");
    Log("JWDiag");
    CloseHandle(CreateThread(NULL, 0, Init, NULL, 0, NULL));
    return TRUE;
}
