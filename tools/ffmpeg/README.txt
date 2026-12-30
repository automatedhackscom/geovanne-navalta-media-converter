Optional native FFmpeg binaries for portable deployment

Place ffmpeg.exe and ffprobe.exe from the SAME full Windows x64 build here.
The build script copies them into dist/tools/ffmpeg. Prefer a static full build
with NVENC, AMF, QSV, libx264, libx265, libvpx, AV1 and standard audio encoders.
Bring any required FFmpeg DLLs along if using a shared build (copy them
manually into dist/tools/ffmpeg). Preserve third-party license notices.
No binaries are bundled. You may instead use a system installation or select
its bin directory in the app.
