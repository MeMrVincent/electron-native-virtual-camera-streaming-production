# FFmpeg placeholder

The application expects FFmpeg binaries under this directory when packaging:

```text
vendor/ffmpeg/
```

Do not commit downloaded FFmpeg binaries to the repository unless you have reviewed and accepted their redistribution license terms.

Recommended layout:

```text
vendor/ffmpeg/bin/ffmpeg.exe
vendor/ffmpeg/bin/ffprobe.exe
```

If you use another layout, update `src/camera-output.js` or the Electron Builder `extraResources` configuration accordingly.
