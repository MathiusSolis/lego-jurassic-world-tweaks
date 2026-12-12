# Reverse-engineering notes

All addresses are for the **Steam** `LEGOJurassicWorld_DX11.exe` (64-bit, PE time stamp `0x55AF8AB1`, image base
`0x140000000`). Offsets are given as `exe+0x...`. There are no symbols: meanings were inferred from code and live
experiments. The code is in `src/legojurassicworldtweaks.c`.

Work was done on Linux (CachyOS, Proton, DXVK, NVIDIA) with the game running at 120 fps, and every change was checked
in game by a human player. The folder also has a 32-bit `LEGOJurassicWorld.exe`; only the DX11 64-bit one (the one
Steam starts) was studied.

## 1. Getting the code

Unlike the older games, this exe has no SteamStub section: the code on disk is the code that runs, so it can be
disassembled directly (`x86_64-w64-mingw32-objdump -d -M intel`).

## 2. Measuring

The symptom: hitches in the hub every time the player crosses from one area to another.

A perf recording of the whole process showed no CPU bursts on the game threads. While crossing, two loader threads
(`NuBgProc-ET`, `m_decodeThread`) worked at full speed for 300-400 ms, and the main and render threads did *less*
work than usual: they were waiting, not computing. perf cannot show what a blocked thread waits for (and
frame-pointer call chains are useless in this exe), so an in-process diagnostic was used (`tools/frame_diag64.c`):

- it is built as a `dinput8.dll` proxy (the exe imports DINPUT8) that forwards `DirectInput8Create` to the system DLL;
- it hooks `IDXGISwapChain::Present` (vtable slot 8, taken from a dummy device and swap chain) and timestamps frames;
- it logs, every second, the number of frames and the longest frame;
- a watchdog thread, while the current frame is late, suspends the presenting thread and the main thread, copies
  `rip` and the first exe return addresses found on their stacks (values in `.text` preceded by a `call`), resumes
  them, and only then resolves module names.

With a 25 ms threshold almost nothing showed up: the hitches are shorter than that at 120 fps. With 12 ms, every
crossing showed up as one to four seconds at 60-100 frames with frames of **16-17 ms**, i.e. 60 fps. In those frames
the main thread was sleeping in a wait called from `exe+0x2C5A4A`, inside the frame limiter.

## 3. The frame limiter

The limiter (around `exe+0x2C58F0`, called once per frame) picks its target frame rate like this:

```
exe+2C5991  movss  xmm8, [10000.0]          ; uncapped, or the user's limit when set
exe+2C59B0  mov    rcx, [streamer]
exe+2C59B7  call   exe+26DAA0               ; returns ([rcx+0x48] == 0): "the streamer is idle"
exe+2C59BC  movss  xmm7, [1.0]
exe+2C59C4  test   al, al
exe+2C59C6  jne    exe+2C59DD               ; idle: keep the target                <- EB
exe+2C59C8  movss  xmm0, [60.0]
exe+2C59D0  comiss xmm0, xmm8
exe+2C59D4  ja     ...                      ; target = min(target, 60)
```

and then sleeps until that frame time has passed (`exe+2C5A45`). So whenever something is loading, the game is
capped at 60 fps. This is the same rule as in LEGO Batman 2, LEGO Pirates of the Caribbean and The LEGO Movie
Videogame (there it falls to 30 too). Making the jump unconditional (`75` → `EB`) keeps the normal target while
loading.

Live test (one byte written through `/proc/PID/mem`): the per-second log stayed at 120 frames with ~8.5 ms maximum
while crossing areas again and again; the player confirmed the hitches were gone.

Pattern used by the mod, from `exe+0x2C59B0`:

```
48 8B 0D ?? ?? ?? ??         mov    rcx, [rip+streamer]
E8 ?? ?? ?? ??               call   idle
F3 0F 10 3D <1.0>            movss  xmm7, [rip+1.0]
84 C0                        test   al, al
75 15                        jne    <keep target>          <- EB
F3 0F 10 05 <60.0>           movss  xmm0, [rip+60.0]
41 0F 2F C0                  comiss xmm0, xmm8
77 04                        ja
```

with both rip-relative constants checked (1.0 and 60.0). Exactly one match is required.

## 4. One-time hitches left (not the game)

After the fix, two single frames of 210 and 265 ms were logged. In both the render thread was waiting inside the
graphics code while it set up a GPU resource (`exe+0x383AD0` and nearby, called from `exe+0x4A16B4`), and the main
thread was just waiting for the render thread. Crossing the same spot again did not repeat them. This matches DXVK
compiling a Vulkan pipeline the first time a new shader/state combination is used; the driver then caches it. It is
not addressed by the mod; the README gives the usual Linux advice (Steam shader pre-caching, keeping NVIDIA's shader
cache).
