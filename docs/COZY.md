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
- Crash 4 OPEN (run t4, 2026-12-01 18:39): debug break in nn::nlibsdk::heap::TlsHeapCentral::UncacheSmallMemory_ (CentralHeap::Free): pointer 0x1140867c90 freed, its span says object size 0x40 but the pointer is +0x10 inside an object (misaligned free). Caller: main+2b8f00 deleting a libc++ long-string buffer via main's operator delete (main+5c8d70) -> sdk free. Single guest thread plus thread 0x10a. Not yet explained: candidates = lifter miscompile of some instruction Unity's code uses, mismatched alloc/free pair across modules, our svc semantics. Next: trace malloc/free pair, check import binding order (main, subsdk0, sdk).

## Tools
- tools/android/ondevice/cozy_run.sh [seconds] [tag]: restart app on the Thor, tap PLAY (170,584), wait, save log + screenshot to out/runs/<tag>.{log,png}. INSTALL=1 installs the APK first.
- Debug: env.txt in the app files dir (EOWRECOMP_TRACE_SVC=1 logs every svc with args/result). Symbolize: see Build/run above. PLT stub resolver idea: stub -> GOT slot -> reloc symbol (scratch script, not committed).

## Requirements from the user
- RTC must be read correctly (the game is RTC-driven; Eden's RTC is buggy). See mycelium T5 and runtime/services/time.c (tz name "UTC" hardcoded, localtime via host, steady clock from process start).
- Target is the Thor, not desktop. Device rule: adb under flock /tmp/thor.lock; do not touch com.eowrecomp.android / org.recomp.za.
