# Third-party notices

CozyRecomp's own code is MIT ([LICENSE](LICENSE)). It is a fork of EoWRecomp, itself based on LAS Recomp and
LASRecomp-Android-Plus (all MIT; their copyright lines are kept in `LICENSE`). The components below keep their own
licenses. Versions are the ones the build scripts pin; the scripts, not this repository, download most of them.

## In this repository

| Component | License | Where |
|---|---|---|
| Dear ImGui 1.91.9 | MIT | `third_party/imgui` (core, backends and `misc/cpp`; `LICENSE.txt` there) |
| SMAA (Jimenez et al.) | MIT | `third_party/smaa` (`LICENSE.txt`) |
| Baloo 2 font | SIL OFL 1.1 | `third_party/fonts/Baloo2` (`OFL.txt`) |
| DejaVu Sans font | Bitstream Vera / DejaVu license | `third_party/fonts/DejaVu` (`LICENSE`) |
| Gradle wrapper | Apache 2.0 | `android/gradle/wrapper` |

## Fetched at build time (pinned by version and hash in `tools/`)

| Component | License | Notes |
|---|---|---|
| SDL 3 | zlib | |
| FFmpeg | LGPL 2.1+ | LGPL-only build, linked dynamically; source: https://ffmpeg.org |
| shaderc, glslang, SPIRV-Tools, SPIRV-Headers | Apache 2.0 | |
| Vulkan-Headers, Vulkan-Loader | Apache 2.0 | |
| Vulkan Memory Allocator, volk | MIT | |
| libadrenotools, liblinkernsbypass | BSD-style (see their repositories) | loads the custom GPU driver |
| Turnip (Mesa) `vulkan.ad07xx.so` | MIT | prebuilt driver package from K11MCH1/AdrenoToolsDrivers (Mesa), bundled in the APK; https://www.mesa3d.org |
| MoltenVK | Apache 2.0 | only for the macOS build of the base project |
| Capstone, python-lz4 | BSD | build-time tools |
| CPython | PSF | build-time / on-phone builder |
| Zig (C compiler), LLVM, musl | MIT; Apache 2.0 with LLVM exceptions; MIT | on-phone builder |
| Android NDK pieces | Apache 2.0 | |

## GPL component in the optional on-phone builder

**Unicorn 2.1.4 (GPL-2.0)** (`libunicorn.so`) is only bundled when the APK is built with `-PonDeviceBuild=true` (the
on-phone code generator, which uses it to resolve jump tables). The default builds, including the APK this project's
author uses, do not contain it. If you build and distribute such an APK, you must offer Unicorn's corresponding
source: https://github.com/unicorn-engine/unicorn (tag 2.1.4). The license texts of that APK's bundled tools are
generated into `assets/licenses/` by `tools/android/ondevice/make_assets.sh`.

## Reference material (no code included)

Switchbrew, envytools, Atmosphere's documentation of the kernel and file system, and the instruction decoders of
Ryujinx (MIT) were read for behaviour and field layouts. Other emulators (for example Eden, GPL-3.0) were used as
behaviour references only; no code from them is included.
