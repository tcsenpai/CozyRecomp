# Cozy Grove on Android (AYN Thor) - port log

Local, private. Never commit game data (NSP, exefs, romfs, keys, save). Game offsets below are for notes only: never publish.

## Game facts (2026-12-01)
- Cozy Grove, title 01003370136EA000, v0 base, Unity 2019.4.17 IL2CPP, NintendoSDK 10.4.1, NVN.
- Modules: main (text 0x2c34d68, ~44 MB), subsdk0 (NvnUtil, dualmono), sdk, rtld (not loaded). No multimedia/glslc modules.
- main build id 1ab78ef7a3f09a41... (launcher BUILD_ID). Program NCA needs the title key from the ticket (nstool --titlekey, tik @0x180).
- Services (npdm): acc:u0 aoc:u apm appletOE audin/audout/audren bcat bsd csrng friend fsp-srv hid hwopus irs ldn mii nfc nifm nim notif nsd nvdrv pctl pl:u prepo set sfdnsres ssl time:u vi:u.
- RomFS has Data/Managed/Metadata/global-metadata.dat (not needed for the static recomp: code is native).
- User save (from Eden): one file `cozygrove`, 564224 B; backup in ../saves/eden-orig/.

## Base
Fork of ~/EoWRecomp (LASRecomp family) as branch `cozy` (local, no remote). Changes so far:
- runtime/modules.h: main, subsdk0, sdk (no subsdk1); kernel.c program id; launcher.mm BUILD_ID/title/strings; update check off.
- Package com.cozyrecomp.android, lib libcozygame.so. JNI symbols are `com_cozyrecomp_...` (a rename that misses these => UnsatisfiedLinkError on folder pick).
- Work dir is `out/` (user's permissions deny `build/`): scripts retargeted build/android -> out/android.
- Env prefix still EOWRECOMP_* (debt); in-app setup reads NSP + prod.keys from ONE folder (phone: Download/Cozy).
- tools/venv -> ~/EoWRecomp/tools/venv; extracted/exefs -> ../game/exefs (for tools/sym.py, symgame.py).

## Build / run (all on this computer, target = Thor)
    export JAVA_HOME=~/.local/opt/jdk21 ANDROID_HOME=~/Android/Sdk
    (cd android && ./gradlew assembleDebug)
    bash tools/android/build_game.sh ../game --apk     # gen (~1 min) + NDK compile (~10 min cold)
    flock /tmp/thor.lock adb install -r android/app/build/outputs/apk/debug/app-debug.apk
Log: /sdcard/Android/data/com.cozyrecomp.android/files/eowrecomp.log (readable by adb). Symbolize a crash:
`cd tools && ./venv/bin/python symgame.py <log> ../out/android/gamelib/arm64-v8a/libcozygame.so`.

## Timeline
- 18:12 first APK. Folder pick crashed: JNI names (fixed).
- 18:28 setup OK, guest runs: 3 modules loaded, sdk init OK, main DT_INIT started.
- Crash 1 FIXED: SIGSEGV 0xc0 in nn::os::AllocateAddressRegion. Cause: main.npdm has SystemResourceSize 0x1000000 but svcGetInfo(16) returned 0, so the SDK left its VammManager (virtual address memory, used by Unity) uninitialized. Now 16 -> 0x1000000 (kernel.c).
- Crash 2 FIXED: abort in nn::mem::StandardAllocator::Initialize (nninitStartup passes a NULL address when VAMM is on; CentralHeap::Init -> nnmem_nlib_virtual_alloc -> nn::os::AllocateAddressRegion(~3.14 GB)). The SDK rounds the request to a 4 GB block; our alias region was exactly 4 GB. ALIAS_SIZE is now 5 GB (rt.h, up to HEAP_BASE).
- Crash 3 FIXED: SIGSEGV in memset inside TlsHeapCentral::Init. svcMapPhysicalMemory zeroed the whole range every time, but Horizon keeps already-mapped pages and the SDK maps the same range again after writing its heap header. kernel.c phys_map(): per-page bitmap (alias region), only new pages are zeroed (pages never mapped are already zero).
- Crash 4 FIXED: it was symbol binding (loader.c resolve): Horizon binds every relocation through the global scope in load order (main, subsdk0, sdk), also for symbols the module defines. main (Unity) overrides operator new/delete/malloc/free; the sdk's libc++ was bound to its own operator delete and freed Unity buffers into the SDK heap (misaligned free that looked like a double free). Now a name hash of the first global definition is used.
- svc 0x32 SetThreadActivity / 0x33 GetThreadContext3 (Unity's GC): cooperative pause at the next svc (kernel.c thread_pause_point). GetInfo(0) CoreMask now 0x7 (3 app cores, as on Horizon).
- phys_map bitmap is now mutex-protected (threads map concurrently; a lost bit re-zeroed live pages: intermittent corrupted frames/semaphores).
- NVN: BindProgram(NULL) tolerated; separable programs (Unity binds one program per stage, bits = stage enum: 0 vertex, 1 fragment, 2 geometry, 3 tess ctrl, 4 tess eval, 5 compute) merged in exec.c. Result: draws run (about 1000 draws/frame, compile ok), the screen is a flat magenta (Unity's error colour or a failed shader: to investigate with EOWRECOMP_SAVE_MSL / [shader] logs).
- Crash 5 OPEN (2026-12-01 20:10, deterministic at ~18 s): null deref in main+662b80 (hash-table lookup on object x0=0, fields +0x158/+0x160), called from main+64f4f0 from main+6660e0: a ring-of-3 command replay (tags like "ERNT"/"DITN"), runs on a worker thread created by Unity right after "[fs] mounted save/save_0" and two CreateThread. It follows "[nvn] BindProgram(NULL)" and a 1.4 s frame stall. A global singleton the replay expects is NULL. Not yet identified; ideas: find the writer of that global (adrp/GOT slot scan), check whether a service call before it returns an error we accept silently (acc:u0 / fs / time:u cmd 202 / set:sys), compare with Eden's log for the same title.
- Debug options: EOWRECOMP_TRACE_SVC=1 (all svc), EOWRECOMP_DUMP_PTRS=1 (memory behind registers at a crash). cozy_run.sh now takes a screenshot every 5 s (out/runs/<tag>_<n>.png).
- License note: Eden (GPL-3.0) is allowed as a reference by the user. Rewrite behavior; if code is copied mark it "from Eden (GPL-3.0)" here and in the source.

## Tools
- tools/android/ondevice/cozy_run.sh [seconds] [tag]: restart app on the Thor, tap PLAY (170,584), wait, save log + screenshot to out/runs/<tag>.{log,png}. INSTALL=1 installs the APK first.
- Debug: env.txt in the app files dir (EOWRECOMP_TRACE_SVC=1 logs every svc with args/result). Symbolize: see Build/run above. PLT stub resolver idea: stub -> GOT slot -> reloc symbol (scratch script, not committed).

## Requirements from the user
- RTC must be read correctly (the game is RTC-driven; Eden's RTC is buggy). See mycelium T5 and runtime/services/time.c (tz name "UTC" hardcoded, localtime via host, steady clock from process start).
- Target is the Thor, not desktop. Device rule: adb under flock /tmp/thor.lock; do not touch com.eowrecomp.android / org.recomp.za.


## Milestone: main menu reached (2026-12-01 ~21:40)
Root cause of the magenta/black screen: (1) device_integer() answered 0 for NVN device info ids >= 58 (e.g. 94
SEPARATE_TEXTURE_BINDINGS_PER_STAGE), Unity then fell back to its error shader; table now filled with Switch values.
(2) Unity uses TEX.B (bindless-style) with a handle = c[2][0x168 + 8i] | c[2][0x568 + 8j] (separate texture + sampler).
translate.c now resolves the two cbuf slots by scanning back (MOV + LOP.OR) -> ShaderTexture.sep/smp_off; cmdbuf.c records
BindSeparateTexture(s)/Sampler(s) (tag 0x100/0x200 in the stage word); exec.c keeps st.stex/st.ssmp and combines them.
Also: svc trace with thread ids, patches.py null-object guard (crash 5) still in place. Screenshot: docs/screenshots/main-menu.jpg


## Milestone: C++ exceptions + input + new game (2026-12-01 ~22:50)
- Input: Unity polls nn::hid::GetNpadStates (plural, ring); only GetNpadState (singular) was hooked -> pad/touch ignored.
  runtime/hle/input.c now has hid_states_* (newest first, older entries repeat with falling sampling numbers).
- nvnTextureGetMemoryPool returned 0; Unity maps pool->Map()+offset to read texel storage -> now returns the guest pool.
- C++ EXCEPTIONS (Unity IL2CPP raises every managed exception as a C++ throw; DOTween safe mode, loaders, engine all catch):
  the guest libunwind (LLVM) runs recompiled, only its cursor layer is replaced (runtime/hle/unwind.c): unw_getcontext /
  init_local / step / get_proc_info / get_reg / set_reg / resume, DWARF CFI interpreter over the module's .eh_frame_hdr
  (Module.eh_hdr from MOD0). unw_resume longjmps to the frame of the function that owns the landing pad.
  Generator: tools/ehpads.py parses every LSDA call-site table; gen.py gives each function with pads a wrapper
  f_X -> EH_RUN(f_X_b) (runtime/cpu.h: registers an EhFrame with setjmp, Cpu.eh_top/lp_resume) and a `goto` per pad at
  the top of the body. 35262 pads in main. loader.c resolve(): `unw_*` JUMP_SLOTs bind to the HLE even though the SDK defines them.
  Debug: EOWRECOMP_EH_TRACE=1.
- Found with: Il2CppDumper (dotnet, roll-forward) on main.nso + global-metadata.dat -> script.json maps guest addresses to
  managed method names (that is how the throw was traced to DOTween Transform.get_localScale on a destroyed target).
- tools/android/ondevice/cozy_newgame.sh: launch, PLAY, A x3 (touch overlay A at 1775,675), screenshots n_1..3.
- Open: sporadic early crash (~1 run in 4-5) in sdk f_100c33b8e0 / f_100c1faf50 with garbage lr (guest stack corruption?);
  FS translate failed "bindless tex handle source" for some shaders; "EoWRecomp stopped" fatal dialog branding.


## Milestone: the world renders, real save loads, RTC fixed (2026-12-02 ~03:00)
Screenshots: docs/screenshots/world.jpg (new game), docs/screenshots/world-eden-save.jpg (the user's own Eden save,
Continue from the title: camp, fire, spirits, inventory, 48,331 coins). 62 fps in the world on the Thor (Adreno 740, Turnip).
- BLACK WORLD, root cause: TEX.B handle = OR of two c[2] loads and they come in either order. The colour-grading LUT builder
  (fs 11ff550600: Unity URP LutBuilder, 8 curve textures) loads the SAMPLER first for six of its eight textures; shader_tex_handle
  (exec.c) assumed texture first -> index out of range -> unbound -> dummy black texture -> black 1024x32 LUT -> the composite
  (fs 11ff551c00) multiplied everything by black. Fix: if handle_offset >= 0x568 and smp_off < 0x568 swap them.
  How it was found (reusable recipe): EOWRECOMP_GLSL_OVERRIDE=<dir> (<code addr>_fs.glsl) to replace one shader, bisecting the
  final composite (output t0 directly = scene fine; output early = fine; output the LUT texture = black) and then overriding the
  LUT builder with an identity LUT (world appeared) -> the builder's inputs, not its math. EOWRECOMP_LOG_TEX=<frame> logs, for
  3-texture fragment draws, what every slot really gets (h 0 / dummy 1 = unbound). EOWRECOMP_LOG_RT=<w>x<h> logs the passes into
  a target of that size and which shaders draw it (+ bank-0/1 constants of the LUT draw).
- RTC: the guest's zone is "UTC" (GetDeviceLocationName; no tzdata to load a rule from) so the HUD clock ran an hour behind the
  device. services/time.c unix_now() now adds the host's gmtoff: the game's "UTC" is the host's local time. Verified: HUD 12:49 AM
  Dec 2 at 00:49 CET. (The save keeps absolute times shifted by the same offset: harmless, they are only compared with the clock.)
- Save import: runtime/services/fs.c copies <files>/import/cozygrove over save/save_0/cozygrove when it is newer than the last import
  (stamp .imported). A shell-pushed file can't be replaced by the app, hence the import dir. The Eden file is the same format
  (name `cozygrove`, header 00 a6 01 ..); Slot 1 showed "Last Played 11/12/2026 6:45 PM, 48331". Continue works.
- Input verified: touch overlay (d-pad moves the character, A/B/X/Y), and the Thor's real controller by injecting events into
  /dev/input/event9 ("Odin Controller", world-writable): `sendevent` BTN_SOUTH(304)=Switch B (closed a panel), BTN_WEST(308) opened the
  quest log, left stick turned the character. Mapping is position based (east=A, south=B, north=X, west=Y): see runtime/hle/bindings.c.
- Region map (kernel.c): QueryMemory's table kept one entry per call and dropped one by start address; now a sorted non-overlapping
  interval map with a lock (splits on partial unmap, merges equal neighbours). A correct fix, but it did NOT cure the crash below.
- New scripts: tools/android/ondevice/cozy_new.sh <tag> [ENV=val ...] (fresh EOWRECOMP_SAVE_DIR=save_<tag>, PLAY, Start, intro skip: first
  boot of a new save takes ~4 min because every pipeline compiles), cozy_slot.sh (save-slot dialog), cozy_press.sh.
- New debug: EOWRECOMP_ONE_CORE=<cpu> (all threads on one core), crash dump prints the guest thread (t<id> handle) and with
  EOWRECOMP_DUMP_PTRS=1 the stack words at sp.

### SOLVED: the sporadic crash (~30% of boots; 0 in 20 boots and 3 full Continue runs after the fix)
Symptom: a guest thread blocked in an svc wakes up and finds its guest STACK overwritten with asset data (Maxwell shader words, a JSON
text, mesh index sequences, floats, zeros), then crashes in the SDK (nn::os semaphore acquire with sem == NULL, the svc 0x18 wrapper reloading
its saved index pointer...). Any phase (title, loading, world, Continue).
Root cause: runtime/kernel.h STACK_BASE (0x1200000000, 1 GB) lay INSIDE the alias region (0x1100000000, 5 GB). The SDK allocates thread-stack
aliases (svcMapMemory dst: Unity's workers get 1-8 MB each) from the stack region and Unity's 4 GB VAMM block (AllocateAddressRegion) from the alias
region; GetInfo(11) entropy randomises both, so in ~30% of layouts they overlapped and Unity's heap (asset loads) overwrote live stacks.
Fix: STACK_BASE = 0x10C0000000 (disjoint from alias 0x1100000000-0x1240000000, heap 0x1240000000 and HLE/TLS below).
How it was found: crash dump now prints the guest thread and (EOWRECOMP_DUMP_PTRS=1) the words at sp: they were JSON text / shader words, i.e.
file data in a stack; the MapMemory dst addresses and CreateThread stack tops of a trace (EOWRECOMP_TRACE_SVC=1) were in 0x12xxxxxxxx, the same range as
the MapPhysicalMemory'd heap blocks. Debug aid kept: EOWRECOMP_STACK_GUARD=1 (read-only svc frame of waiting threads, reports a foreign writer).
Also fixed on the way (real but not THE cause): thread_new handed out ids/TLS slots without the lock (two concurrent CreateThread could share a
TLS block: IPC buffer and current-thread pointer), and QueryMemory's region table (above).
Lesson for the kit: never let the regions a guest SDK reads with GetInfo (alias, heap, stack, ASLR) overlap; check them against each other.

## Performance and state at the end of the overnight session (2026-12-02 ~04:45)
- Camp scene with the real save: the game's main thread is the limit (simpleperf stat 8 s: 7.2 s of CPU = 90% of a core; the render thread 47%;
  workers 16%). `device/perf.sh stat` of the kit. GPU ~33% busy. Code is built -O2 already.
- CPU placement A/B (mean of the last 10 fps samples at the camp, two runs each): render-on-fastest (old default) 41.4 / 42.5; main-on-fastest 42.7 / 43.9;
  `big` (both threads on all four big cores, scheduler chooses) 45.6 / 45.6 -> `big` is now the default (platform/android.c; EOWRECOMP_AFFINITY=render|main to compare).
  Final build: Continue with the real save 45.5 fps; fresh intro scene ~62 fps.
- Driver: Turnip 26.0.0 R8 (Mesa 26.0.0-devel, Vulkan 1.4.335, libadrenotools) is what runs; it compiles every shader of this title. Turnip 27.0.0 R2 (better for another title
  of the kit) is not tested here; EOWRECOMP_DRIVER=<abs path> can load another build without repacking.
- Audio: audout opens 48000 Hz stereo, the app has a started AAudio stream (dumpsys audio); not listened to.
- Save: the user's Eden save is imported (import/cozygrove) and plays; the file in save/save_0 is now the game's. A copy of the original is in saves/eden-orig (not in git).
- Open / next: pacing in busy scenes (main thread bound: a recompiled-code profile of the main thread would show whether HLE/dispatch or game code dominates; tools: EOWRECOMP_FNPROF
  build); Continue + long play session soak test; Turnip 27 comparison; the mapping of the face buttons (position based, west = Y) should be confirmed on the Thor by the user.
- Test recipes: tools/android/ondevice/cozy_cont.sh <tag> [ENV=val] (Continue, fps), cozy_new.sh <tag> (fresh save), cozy_press.sh, cozy_slot.sh. A series of runs leaves env.txt:
  remove it with `adb shell rm -f /sdcard/Android/data/com.cozyrecomp.android/files/env.txt`.

## Follow-up (2026-12-02 morning): icon, fullscreen, Turnip 27
- Icon: original campfire icon generated by tools/android/make_icon.py (mipmap-*/ic_launcher.png).
- Letterbox fixed: the window reported 1920x970 on the Thor (55 px short at both ends: system bars' insets even when hidden),
  so the game drew a smaller 16:9 picture with black bars. EowActivity now does setDecorFitsSystemWindows(false) +
  cutout SHORT_EDGES: swapchain 1920x1080, edges filled (docs/screenshots/world-fullscreen.jpg). Cost: ~49 -> ~46 fps (7% more pixels).
- Turnip v27.0.0-20261201 (Banners-Turnip, Mesa 0bcc50d) vs R8 (v26.0.0): 47.0 vs 49.3 fps in the camp; no gain, R8 stays.
  Note: EOWRECOMP_DRIVER=<file> only finds files already in files/res (extracted once from the APK, not refreshed on reinstall);
  a missing file silently falls back to the system driver (42.9 fps, so Turnip beats the Qualcomm driver here).
- Profile (simpleperf, camp, no symbols for libmain): 78% of CPU in recompiled guest code, 12% runtime, 2% Turnip. Main thread = 47% of
  samples; ~13% of it in ONE function: sdk f_700c530cb0 = guest memcpy (aligning forward copy, byte-shuffle loop).
  tools/patches.py replaces its body with host memmove: camp 45.3 -> 50.8 fps, 2 Continue runs + 1 new game, 0 crashes, same picture.
  Next candidates: other libc hot spots (see rt_dispatch 7% on main: indirect calls), +c8a61c4 = __aarch64_cas4_acq_rel (atomics helper).

## Follow-up (2026-12-02 afternoon): input, loading, logs

- Gamepad "dead" in one test session was self-inflicted: EOWRECOMP_INPUT=<anything> turns on the scripted-input mode, which ignores
  keyboard, mouse and controllers (runtime/hle/input.c). Do not use it to log button events. A physical A can be injected
  without touching the Thor: `adb shell sendevent /dev/input/event9 1 304 1; sendevent ... 0 0 0` (Odin Controller).
- Pad default by label (A=SDL south...) confirmed by the user on the Thor.
- Loading (Continue): about 61 s = one 22.5 s single-frame stall on the main thread (the first frame after A) + about 38 s of bar at 30 fps.
  Shaders/IO/GPU are small (<5% each). EOWRECOMP_AFFINITY=0: 63.4 s (no gain, kept the default). HLE of the sdk's memset/memmove/memcmp/strlen/strcmp
  (tools/patches.py): 58.7 s, camp 54.4 fps.
- Profile of the stall (simpleperf, out/prof_load, 95% on one thread): flat, no guest function above 2.6%; runtime overhead is rt_dispatch 8.3%,
  sigsetjmp + cookie 5.3% (EH_RUN), __aarch64_cas4_acq_rel 2.6%. Realistic ceiling of fixing those: about 1 s of 22. Not worth the risk.
- cmdbuf "out of command memory" is the normal chunk hand-over (6000 lines in 20 min): log now opt-in (EOWRECOMP_LOG_CMDMEM).
- Pacing: 7 drops to the game's 30 fps mode in 20 min of play (runtime/nvn/vulkan/exec.c), the likely source of the rare stutters.
- Dual-screen companion panel: study in docs/DUALSCREEN_STUDY.md, tracked as epic E2 in mycelium (on hold).
