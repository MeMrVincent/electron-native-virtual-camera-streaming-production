# Vincent Virtual Camera Studio Production

Windows-only Electron production template for streaming screen capture, local video, or network streams (RTMP/HLS/HTTP-FLV) into a native DirectShow virtual camera without OBS.

This repository is the multi-brand production edition. It keeps the demo and DIY targets separate through `config/brand.config.js`, `config/builder.config.js`, and `scripts/pre-build.js`. Use the demo repository when you only need a smaller single-target example.

## Features

- Native C++ DirectShow virtual camera filter.
- Shared-memory frame pipeline between FFmpeg and the camera filter.
- Screen capture, local video playlist, and network stream input modes.
- Aspect-ratio protection with pillarbox/letterbox handling.
- English, Chinese, and Japanese UI pages.
- Multi-brand build targets with isolated product names, app IDs, output folders, camera names, and generated CLSIDs.

## Requirements

- Windows 10/11.
- Node.js and npm.
- CMake available on `PATH`.
- Visual Studio 2022 Build Tools, including Desktop development with C++.
- Administrator terminal for camera driver registration and unregistration.
- FFmpeg binaries placed under `vendor/ffmpeg/` before packaging or running stream output that depends on bundled FFmpeg.

Recommended FFmpeg layout:

```text
vendor/ffmpeg/bin/ffmpeg.exe
vendor/ffmpeg/bin/ffprobe.exe
```

FFmpeg binaries are intentionally ignored by Git. Check the FFmpeg license and redistribution terms before shipping installers.

## Quick Start

```powershell
npm ci
npm run check
npm run native:build
npm start
```

To register the current camera manually, run PowerShell or `reg.bat` as Administrator:

```powershell
npm run native:register
```

To unregister it later:

```powershell
npm run native:unregister
```

## Production Build Targets

The pre-build pipeline rewrites the DirectShow camera friendly name, generates an isolated GUID, rebuilds native components, and then starts Electron Builder.

```powershell
# Demo brand, test environment. Output: dist/test/demo/
npm run build-demo-test

# Demo brand, production environment. Output: dist/prod/demo/
npm run build-demo-prod

# DIY brand, test environment. Output: dist/test/diy/
npm run build-diy-test

# DIY brand, production environment. Output: dist/prod/diy/
npm run build-diy-prod
```

Brand definitions live in `config/brand.config.js`. Add new brands there instead of hard-coding names across the app.

## Project Structure

```text
main.js                  Electron main process and IPC.
preload.js               Safe renderer bridge.
src/app.js               Renderer UI logic.
src/camera-output.js     FFmpeg process pipeline controller.
src/vcam-registry.js     DirectShow DLL registration helper.
config/brand.config.js   Brand, app ID, product, and camera name definitions.
config/builder.config.js Dynamic Electron Builder configuration.
scripts/pre-build.js     Brand-aware native rebuild orchestration.
html/                    Localized UI pages and styles.
native/                  C++ CMake projects for the DirectShow DLL and frame writer.
logo/                    Brand icons.
build/                   NSIS installer hooks.
vendor/ffmpeg/           Local FFmpeg binaries, not committed.
```

## FAQ and Manual Recovery

If you accidentally click **"No"** during installation and skip virtual camera driver registration, or if security software blocks registration, the camera may not appear in streaming clients. Use either method below to register it manually:

- Method A: Right-click the desktop shortcut, choose **"Open file location"**, then right-click `reg.bat` in the installation directory and choose **"Run as administrator"**.
- Method B: Open CMD or PowerShell as Administrator in the installation directory, then run:

```cmd
regsvr32.exe /s resources/native/virtual-camera/build/Release/VincentVirtualCameraRuntime.dll
regsvr32.exe /s resources/native/virtual-camera/build-x86/Release/VincentVirtualCameraRuntime.dll
```

## Notes for GitHub Releases

- Do not commit `node_modules/`, `dist/`, generated DLL/EXE files, downloaded FFmpeg binaries, or signing certificates.
- Build native artifacts from source for each brand before packaging.
- Test each brand installer on a clean Windows machine or VM.
- Keep test and production app IDs distinct so both can be installed safely during QA.

## License

MIT. See `LICENSE`.

## About the Code

This project was co-developed through the collaboration of Codex and Google Antigravity.