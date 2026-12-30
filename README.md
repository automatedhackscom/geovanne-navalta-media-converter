# Geo Media Converter v2.0.4
## Native C++20, Advanced GPU Acceleration & Intelligent Compression Edition

Ang v2.0.2 ay bagong native desktop implementation ng dating Python-based converter.
Ginagamit nito ang C++20, MSYS2 UCRT64, Qt 6 Widgets, CMake/Ninja at native
FFmpeg/FFprobe executables. Wala itong Python, PyInstaller, pip, Electron, browser,
WASM o cloud API dependency. Lokal ang lahat ng media processing.

## v2.0.4 — Intel QSV Frame-rate Recovery & Live Analysis

- Keeps the original native GPU attempt. If QSV rejects the frame rate, retries
  once using an explicitly filtered and declared conventional constant frame rate.
- Estimates source cadence from video packet timestamps when recovering WebM
  duration, instead of trusting a potentially unusual metadata frame rate.
- Honors explicit Max FPS; logs CFR normalization and warns that frames can be
  duplicated or dropped. If the retry fails, existing CPU fallback remains.
- Shows indeterminate progress, elapsed time and inspected media time during
  WebM duration recovery; no fake percentage when duration is unknown.
- Retains existing conversion, compression, UI, format support, file safety,
  settings persistence and build safeguards. Actual GPU availability and speed
  depend on your source and Intel hardware/driver.

## v2.0.3 — Ninja Manifest Regeneration Loop Fix

- Fixed the build workflow that could repeatedly re-run CMake and report
  "manifest 'build.ninja' still dirty after 100 tries".
- Explicit CMake configuration at every build and test invocation, with
  CMAKE_SUPPRESS_REGENERATION=ON. Always use build.bat or explicitly configure
  CMake after changing CMakeLists.txt; direct Ninja builds do not regenerate it.
- Local timestamp preflight repairs only future-dated project source files.
  It never changes file contents, system time, installed MSYS2, Qt, or FFmpeg.
- ZIP file timestamps normalized to a consistent historical date so extraction
  does not introduce future-dated project dependencies.
- Separate build-tests directory prevents a test-only configuration from
  changing the GUI build cache.
- Conversion, GPU detection, WebM duration recovery, and remux fallback from
  v2.0.2 are preserved unchanged.

If the old build is still looping, stop it with Ctrl+C and extract the new
ZIP to a separate folder. Run build.bat again. Check Windows Settings > Time
& language > Date & time if your actual computer clock is wrong. No reinstall
is required. The scripts do not modify system time or other installed programs.

## v2.0.2 — Smart Remux Fallback & WebM Duration Recovery

- VP8 to MP4/MOV bypasses incompatible stream copy.
- Failed remux retries with selected quality encoder and CPU fallback. Re-encoding is reported as a warning.
- WebM files missing duration are scanned for packet timestamps; this may take time on large files.
- Remux retains selected codec, hardware and quality settings for fallback.

## Previous Windows FFprobe Compatibility & Intel QSV Diagnostics Fix
- Inayos ang Windows CRLF/BOM handling sa metadata parser; dati, ang trailing
  carriage return ay maaaring magresulta sa maling “No supported media stream found”.
- Inalis ang brittle regular-expression matching para sa stream metadata.
- May automatic default/section-writer fallback na may extended probing budget.
- Improved error details kung pareho pa ring walang mabasang stream.
- Mas malinaw na FFprobe at encoder diagnostic logs; hindi kailangang mag-install
  ng NVIDIA/AMD DLLs kung Intel Quick Sync ang available na hardware.
- Existing conversion logic, formats, UI, settings, installer AppId at build
  workflow ay pinanatili. I-build ang bagong project sa hiwalay na folder.

Para sa PC na may H.264 QSV, HEVC QSV at VP9 QSV na usable sa GPU test,
piliin ang **Intel** o **Auto GPU**. Para sa AV1 na unsupported ng QSV
runtime, automatic na gagamit ng available CPU encoder kung supported.

## Windows build at paggamit

### 1. Ihanda ang existing development environment
Default compiler path: **D:/msys64/ucrt64/bin/g++.exe**.
Awtomatikong hinahanap din ng scripts ang C:/msys64, o ang custom MSYS2_ROOT
environment variable. Gumamit ng 64-bit UCRT64 environment, hindi MINGW32/MSYS.

Kailangan ang:
- MSYS2 UCRT64 GCC/G++ na may C++20 at std::thread support
- UCRT64 CMake 3.21+ at Ninja
- UCRT64 Qt 6.2+ Base/Widgets
- Native Windows x64 FFmpeg at FFprobe (full build)

Kung mayroon ka nang compiler at dependencies, puwedeng laktawan ang setup.
Kung kulang ang Qt 6, CMake o Ninja, patakbuhin ang **setup.bat** at sagutin ang
confirmation prompt. Hindi nito sadyang ia-upgrade ang existing GCC kung
naroon na ito, bagamat pacman ay maaaring humiling ng compatible dependency
updates. Kung stale ang MSYS2 package database, sundin ang normal update
procedure ng MSYS2 bago ulitin ang setup.

Maaaring mag-install ng FFmpeg gamit ang optional WinGet prompt o kumuha ng
full Windows build mula sa FFmpeg download page. Maaari ring ilagay ang
ffmpeg.exe at ffprobe.exe sa tools/ffmpeg/ bago mag-build. Gumamit ng parehong
FFmpeg distribution para sa dalawang executable at panatilihin ang license
notices. Mas simple ang portable deployment kung static ang FFmpeg build.

### 2. I-build
Double-click **build.bat**. Gumagawa ito ng CMake/Ninja Release build sa build/,
at kinokopya ang native executable at Qt/UCRT64 runtime dependencies sa dist/.
Gumagamit ang deployment script ng Qt deployment utility kapag available at
recursive PE import scanning upang kopyahin ang kinakailangang MSYS2 DLLs.

Output: **dist/GeoMediaConverter.exe**.

Huwag ilipat nang mag-isa ang EXE kung kailangan nitong kasama ang Qt DLLs.
Ilipat ang buong dist/ folder. Ang FFmpeg ay external dependency pa rin:
puwedeng ilagay sa dist/tools/ffmpeg, system PATH, o pumili ng bin folder sa app.
Kung shared FFmpeg build ang ginagamit, ikopya rin ang required FFmpeg DLLs.

### 3. I-run
Double-click **run.bat**, o direktang buksan ang dist/GeoMediaConverter.exe.
I-click ang **Test GPU & FFmpeg**, pagkatapos tingnan ang Activity log.
Kung hindi makita ang FFmpeg, piliin ang folder kung saan parehong naroon ang
ffmpeg.exe at ffprobe.exe sa Engine configuration.

### 4. Optional installer
Pagkatapos mag-build, buksan ang installer/GeoMediaConverter.iss gamit ang
Inno Setup 6 at i-compile. Ang installer configuration ay per-user at hindi
nangangailangan ng admin sa normal na installation. Hindi kasama ang
precompiled installer; hindi kailangang mag-install ng Inno Setup para
magamit ang portable dist/ application.

## Mga feature

| Kategorya | Kakayahan |
|---|---|
| Native engine | Direktang FFmpeg at FFprobe process orchestration sa C++20 |
| GPU encoding | NVIDIA NVENC, Intel QSV, AMD AMF; AV1/VP9 hardware encoding kung supported |
| Reliability | Real synthetic encode test, codec enumeration, fallback sa CPU |
| Parallel batch | 1–4 simultaneous workers, default 1 |
| Quality compression | CRF, CQ, constant-quality/preset controls |
| Target size | Relative reduction, absolute MiB cap, stricter-of-both, bitrate retries |
| Two-pass | H.264, VP9, libaom-AV1 sa CPU target-size mode |
| Remux | Stream-copy kapag compatible ang source codec at output container |
| Lossless | FFV1 + FLAC sa MKV, FLAC audio, PNG still image |
| Queue | Files, recursive folders, drag-and-drop, duplicate path filtering |
| Feedback | Live percent, speed, ETA, encoder/stage, per-file result at log |
| Safety | Original never overwritten, temp outputs verified bago publish, collision suffix |
| Cancellation | Cancel active processes; stop after active files; cleanup ng partial results |
| Preferences | QSettings INI sa application local data directory |
| Export | Native C++ ZIP64, UTF-8 filenames, CRC32 at streaming file writes |
| UI | Original dark navy/teal Qt Widgets design at embedded ICO |
| Distribution | CMake/Ninja Release, Qt runtime deployment, Inno Setup configuration |

## Supported formats at codecs
**Video input:** MP4, MKV, MOV, WebM, AVI, M4V, MPG, MPEG, WMV, FLV, TS,
MTS, M2TS, 3GP, OGV, VOB at iba pang formats na kayang i-decode ng FFmpeg.

**Video output:** MP4, MKV, MOV, WebM, AVI.
- MP4: H.264, H.265, AV1
- MKV: H.264, H.265, AV1, VP9, FFV1 (lossless)
- MOV: H.264, H.265
- WebM: VP9, AV1
- AVI: H.264, MPEG-4

**Audio output:** MP3, M4A/AAC, FLAC, WAV (24-bit PCM), OGG/Vorbis, Opus.
Puwedeng i-extract ang audio mula sa video.

**Image output:** JPEG, PNG, WebP, BMP, TIFF, animated GIF.
Ang non-GIF image output ay first-frame export. GIF ay animation at
default 15 FPS kung walang explicit FPS cap. Ang file picker ay may
All files option para sa iba pang FFmpeg-decodable media.

Ang actual supported codecs ay nakadepende sa FFmpeg build, GPU at drivers.
AV1 software encoding ay SVT-AV1 first, libaom-AV1 fallback. AVI compatibility
ay nakadepende rin sa player. H.264/MP4 ang pinakamadaling default.

## Quality-focused compression

| Profile | Quality control | CPU preset | Audio |
|---|---:|---|---:|
| Near-original | 17 | slow | 256 kbps |
| High quality | 20 | medium | 192 kbps |
| Balanced | 23 | medium | 160 kbps |
| Compact | 28 | fast | 128 kbps |
| Maximum compression | 32 | slow | 96 kbps |

Ang quality control ay codec-specific CRF/CQ/QP; mas mababa ang value ay
karaniwang mas mataas na quality, ngunit hindi pareho ang numerong ito
sa bawat encoder. Puwedeng baguhin ang numeric setting.

### Quality mode
H.264 ay recommended para sa widest compatibility; H.265/AV1/VP9 ay
maaaring magbigay ng mas mahusay na compression para sa parehong perceptual
quality, depende sa content at encoder. Gumamit ng CPU slow kung mas mahalaga
ang compression efficiency kaysa speed. Hardware encode ay madalas mas mabilis
pero hindi laging pinakamaliit ang resulta.

### Target size mode
Ang budget ay kinukuha mula sa source size reduction at/o explicit maximum MiB.
Gumagamit ng mas mahigpit na limit kapag parehong naka-set. May allowance para
sa audio/container overhead; sinusubukan ang two-pass CPU kung applicable.
Pagkatapos ng bawat encode, actual file size ang sinusuri. Kapag oversize,
ina-adjust ang video bitrate at inuulit ayon sa attempts. Sa strict mode,
walang file na ipo-publish kung hindi maabot ang cap. Sa non-strict mode,
pinapanatili ang pinakamaliit na verified output na may warning.

Maximum attempts ay per usable encoder, hindi total batch attempts. Ang
progress ay maaaring mag-reset kapag kailangan ng bagong pass/attempt.
Hindi awtomatikong ibinababa ang resolution o FPS para lang maabot ang cap.
Ang original ay pinapanatili maliban sa explicit max height/FPS; ang odd video
dimensions ay maaaring i-pad para sa 4:2:0 compatibility.

### Remux at lossless
Remux copies the primary existing encoded streams when compatible; otherwise it retries with quality encoding.
Hindi ito guaranteed na magpapaliit ng file; incompatible container/codec
combinations fail visibly. FFV1 at FLAC are lossless encoding options for
compatible decoded formats, ngunit kadalasan mas malaki kaysa lossy files.
Ang ordinary lossy compression ay hindi universally makapagbibigay ng
malaking reduction na walang kahit anong quality loss. Walang perceptual
quality score o pixel-by-pixel comparison na awtomatikong ginagawa.

Standard video encode uses 8-bit 4:2:0 compatibility output. Ang high-bit-depth
o HDR sources ay maaaring mawalan ng precision; may warning sa detected HDR
sources, ngunit wala pang automatic tone mapping. Gumamit ng remux kung
kailangan panatilihin ang original stream. FFV1 preservation ay nakadepende
sa decoded pixel format at anumang selected filters.

## GPU at multithreading
Sinusuri ng app ang actual encoder list ng FFmpeg, pagkatapos ay nagpapatakbo
ng synthetic test encode para sa bawat compatible hardware encoder. Hindi
sapat na nakalista lang ang encoder. Sa Auto GPU, inuuna ang gumaganang
hardware candidates, kasunod ang CPU. Sa NVIDIA/Intel/AMD preference,
vendor-specific candidates ang ginagamit, may CPU fallback pa rin.

Ang physical GPU encoding ay kailangang suportado ng hardware, driver at
FFmpeg build. Maaaring gumamit ng CPU ang decoding at filtering; hardware
acceleration dito ay hardware **encoding**. Ang successful smoke test ay
hindi garantiya na lahat ng resolutions/pixel formats ay supported. May
fallback kapag nabigo ang aktuwal na encode.

Ang 1–4 worker option ay nagpapahintulot ng parallel file conversion. Default
1 para sa stability; mas mataas na workers ay maaaring makatulong sa CPU,
storage o GPU throughput ngunit maaari ring bumagal dahil sa contention.
May per-GPU encoder-session, memory at thermal limits. Gumamit ng 1 worker
kung may hardware encoder initialization errors.

## Output protection
- Original source filenames/content ay hindi ino-overwrite.
- Output names use _converted, _converted_2, etc. Parallel workers ay
  synchronized sa publication ng final output.
- Temporary files ay may random unique names at tinatanggal kapag failed o cancelled.
- FFprobe validates existence, streams at approximate duration bago publish.
  Hindi nito dini-decode bawat output frame o sinusukat ang exact perceptual quality.
- First non-cover-art visual stream at first audio stream lamang ang pinipili.
  Subtitles, additional audio tracks at chapters ay hindi kasama; metadata
  preservation is best-effort. Walang DRM bypass.
- ZIP export includes successful outputs from this session; uses stored ZIP64
  to avoid pointless additional compression of encoded media. It uses CRC32
  and streaming file data. Existing archive filename is not overwritten.
- Preferences persist automatically on normal close/batch start or via Save
  preferences. The queue is session-only.

## Test and validation
**test.bat** runs the compiled C++20 integration test executable with synthetic
media in a temporary directory, not your personal files. It requires a full
FFmpeg build. Optional: pass custom FFmpeg path to build-tests/GeoEngineTests.exe.
TEST_RESULTS.txt contains the actual native Linux/GCC/FFmpeg test output.
The test suite covers video codecs, audio/image conversion, remux, two-pass,
strict limits, Unicode filenames, parallel collision protection, cancellation,
ZIP64 and cleanup. The portable core was compiled with -Wall -Wextra
-Wpedantic -Werror.

IMPORTANT: This deliverable is the complete C++20 source project and build
workflow, not a precompiled Windows executable. The development container
did not include Windows, MSYS2, Qt 6 headers or physical GPUs. The Qt interface,
Windows-specific process/deployment code, actual Windows build and physical
GPU acceleration must be validated on the target Windows PC. Linux core tests
verify the cross-platform orchestration and fallback, not Windows GPU drivers.
No Python runtime is required.

## Project structure
GeoMediaConverterV2/
- src/main.cpp, mainwindow.hpp/.cpp : Qt Widgets frontend and batch scheduler
- src/process.hpp/.cpp : native Windows CreateProcessW and POSIX process runner
- src/engine.hpp/.cpp : FFmpeg/FFprobe, compression, codec selection and validation
- src/zip.hpp/.cpp : ZIP64/CRC32 archive exporter
- assets/app.ico, app.png, app.rc, assets.qrc : application branding/resources
- tests/test_engine.cpp : native automated integration tests
- scripts/msys-env.bat, deploy.ps1 : build environment/runtime packaging
- CMakeLists.txt : native C++20 build configuration
- setup.bat, build.bat, run.bat, test.bat, clean.bat
- installer/GeoMediaConverter.iss
- tools/ffmpeg/README.txt
- TEST_RESULTS.txt

Third-party Qt/FFmpeg/Inno Setup programs and binaries are not supplied in
the source ZIP. Follow the applicable third-party licenses if redistributing
a deployed application.
