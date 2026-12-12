/*
 * LegoJurassicWorldTweaks: fixes for LEGO Jurassic World (Steam, 64-bit LEGOJurassicWorld_DX11.exe).
 *
 * Stutter fix. The game's frame limiter aims at the chosen frame rate (uncapped by default), but while the streamer
 * is busy loading it caps the target at 60 fps. In the hub the game loads the next area every time you cross into
 * it, so above 60 fps it drops to 60 for a few seconds at every crossing, which feels like a hitch. The jump that
 * skips that branch is made unconditional (jne -> jmp), so loading no longer changes the target.
 *
 * The code is found by its shape (byte pattern plus checks on the 1.0 and 60.0 constants it reads), not a fixed
 * address, so other builds work if the code is the same. Exactly one match is required.
 */
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define VERSION "0.1"

static FILE *g_log;
static char g_ini[MAX_PATH + 48];
static int g_fix_stutter = 1;

static void Log(const char *fmt, ...)
{
    va_list ap;

    if (!g_log)
        return;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

static int Write(uintptr_t addr, const void *bytes, size_t len)
{
    DWORD old;

    if (!VirtualProtect((void *)addr, len, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    memcpy((void *)addr, bytes, len);
    VirtualProtect((void *)addr, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)addr, len);
    return 1;
}

/* Byte pattern: -1 = any byte. Frame limiter (exe+0x2C59B0 in the Steam LEGOJurassicWorld_DX11.exe). */
static const short k_limiter[] = {
    0x48, 0x8b, 0x0d, -1, -1, -1, -1,    /* mov rcx, [rip+streamer]                       */
    0xe8, -1, -1, -1, -1,                /* call idle()  (= [rcx+0x48] == 0)              */
    0xf3, 0x0f, 0x10, 0x3d, -1, -1, -1, -1, /* movss xmm7, [rip+1.0]                       */
    0x84, 0xc0,                          /* test al, al                                   */
    0x75, 0x15,                          /* jne <keep the normal target>  -> EB           */
    0xf3, 0x0f, 0x10, 0x05, -1, -1, -1, -1, /* movss xmm0, [rip+60.0]                      */
    0x41, 0x0f, 0x2f, 0xc0,              /* comiss xmm0, xmm8                             */
    0x77, 0x04,                          /* ja                                            */
};
#define SIG_LEN    (sizeof k_limiter / sizeof k_limiter[0])
#define SIG_JNE    22

static int Readable(const void *p, size_t n)
{
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(p, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
        return 0;
    return (const char *)p + n <= (const char *)mi.BaseAddress + mi.RegionSize;
}

/* float referenced by a rip-relative operand whose disp32 is at p+disp_at and whose instruction ends at p+end */
static int RipFloat(const unsigned char *p, size_t disp_at, size_t end, float lo, float hi)
{
    const float *f = (const float *)(p + end + *(const int32_t *)(p + disp_at));
    return Readable(f, sizeof *f) && *f >= lo && *f <= hi;
}

/* Exactly one match is required. */
static uintptr_t FindLimiter(void)
{
    const unsigned char *base = (const unsigned char *)GetModuleHandleA(NULL);
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    uintptr_t found = 0;
    int count = 0;

    for (int s = 0; s < nt->FileHeader.NumberOfSections; s++, sec++) {
        const unsigned char *p, *end;
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || memcmp(sec->Name, ".text", 5))
            continue;
        p = base + sec->VirtualAddress;
        end = p + sec->Misc.VirtualSize - SIG_LEN;
        for (; p < end; p++) {
            size_t i;
            if (p[0] != 0x48 || p[1] != 0x8b || p[2] != 0x0d)
                continue;
            for (i = 0; i < SIG_LEN && (k_limiter[i] < 0 || p[i] == (unsigned char)k_limiter[i]); i++)
                ;
            if (i < SIG_LEN)
                continue;
            if (!RipFloat(p, 0x10, 0x14, 0.99f, 1.01f) || !RipFloat(p, 0x1c, 0x20, 59.9f, 60.1f))
                continue;
            found = (uintptr_t)p;
            count++;
        }
    }
    return count == 1 ? found : 0;
}

static DWORD WINAPI StutterFixThread(void *arg)
{
    static const unsigned char jmp = 0xeb;
    uintptr_t at = 0;
    (void)arg;
    /* look again for up to 60 s, in case the code is not there yet (protected or unpacked builds) */
    for (int i = 0; i < 600 && !(at = FindLimiter()); i++)
        Sleep(100);
    if (!at)
        Log("Stutter fix: NOT installed (the frame limiter was not found: different game version?)");
    else if (Write(at + SIG_JNE, &jmp, 1))
        Log("Stutter fix: on (frame limiter found at exe+0x%llX)",
            (unsigned long long)(at - (uintptr_t)GetModuleHandleA(NULL)));
    else
        Log("Stutter fix: NOT installed (VirtualProtect failed)");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    char path[MAX_PATH], *slash, buf[32];
    (void)reserved;

    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(inst);
    GetModuleFileNameA(inst, path, MAX_PATH);
    slash = strrchr(path, '\\');
    if (slash)
        *slash = '\0';
    snprintf(g_ini, sizeof g_ini, "%s\\LegoJurassicWorldTweaks.ini", path);
    {
        char logp[MAX_PATH + 48];
        snprintf(logp, sizeof logp, "%s\\LegoJurassicWorldTweaks.log", path);
        g_log = fopen(logp, "w");
    }
    Log("LegoJurassicWorldTweaks %s", VERSION);
    GetPrivateProfileStringA("LegoJurassicWorldTweaks", "FixStutter", "on", buf, sizeof buf, g_ini);
    g_fix_stutter = !(buf[0] == '0' || !_strnicmp(buf, "off", 3) || !_strnicmp(buf, "no", 2) ||
                      !_strnicmp(buf, "false", 5));
    if (g_fix_stutter)
        CloseHandle(CreateThread(NULL, 0, StutterFixThread, NULL, 0, NULL));
    else
        Log("Stutter fix: off (FixStutter = off)");
    return TRUE;
}
