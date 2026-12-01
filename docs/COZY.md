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
