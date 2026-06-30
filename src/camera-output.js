const { spawn, execFileSync } = require('child_process');
const path = require('path');
const fs = require('fs');

const DEFAULT_WIDTH = 1280;
const DEFAULT_HEIGHT = 720;
const DEFAULT_FPS = 30;

let ffmpegProcess = null;
let writerProcess = null;
let activeSource = null;
let lastError = null;
let statusCallback = null;

function writerPath() {
  return path.join(__dirname, '..', 'native', 'media-service', 'build', 'Release', 'VincentFrameWriter.exe');
}

function ffmpegPath() {
  // 1. Try relative path in development environment
  let localFFmpeg = path.join(__dirname, '..', 'vendor', 'ffmpeg', 'bin', 'ffmpeg.exe');
  if (fs.existsSync(localFFmpeg)) {
    return localFFmpeg;
  }
  // 2. Try physical path under resourcesPath in production packaged environment
  localFFmpeg = path.join(process.resourcesPath, 'vendor', 'ffmpeg', 'bin', 'ffmpeg.exe');
  if (fs.existsSync(localFFmpeg)) {
    return localFFmpeg;
  }
  // 3. Fallback to system environment variable or search PATH
  return process.env.VINCENT_FFMPEG || 'ffmpeg';
}

function checkFFmpegAvailable() {
  const ffmpeg = ffmpegPath();
  try {
    execFileSync(ffmpeg, ['-version'], { stdio: 'ignore' });
    return { available: true, path: ffmpeg };
  } catch (e) {
    return { available: false, error: e.message, path: ffmpeg };
  }
}

function scaleFilter(width = DEFAULT_WIDTH, height = DEFAULT_HEIGHT) {
  return `scale=${width}:${height}:force_original_aspect_ratio=decrease,pad=${width}:${height}:(ow-iw)/2:(oh-ih)/2,format=bgr24`;
}

function killProcess(proc) {
  if (!proc || proc.killed) return;
  try {
    proc.kill('SIGTERM');
  } catch (_) {}
  setTimeout(() => {
    try {
      if (!proc.killed) proc.kill('SIGKILL');
    } catch (_) {}
  }, 800).unref?.();
}

function stopPipeline() {
  if (ffmpegProcess?.stdout && writerProcess?.stdin) {
    try { ffmpegProcess.stdout.unpipe(writerProcess.stdin); } catch (_) {}
  }
  killProcess(ffmpegProcess);
  killProcess(writerProcess);
  ffmpegProcess = null;
  writerProcess = null;
  activeSource = null;
  notifyStatus();
}

function startPipeline(source, ffmpegArgs, { width = DEFAULT_WIDTH, height = DEFAULT_HEIGHT, fps = DEFAULT_FPS } = {}) {
  stopPipeline();
  lastError = null;

  const wPath = writerPath();
  if (!fs.existsSync(wPath)) {
    lastError = `Frame writer binary was not found: ${wPath}. Build the native modules first.`;
    console.error(lastError);
    notifyStatus();
    return getStatus();
  }

  const check = checkFFmpegAvailable();
  if (!check.available) {
    lastError = `FFmpeg is not available. Put FFmpeg at ${check.path}, set VINCENT_FFMPEG, or add ffmpeg to PATH.`;
    console.error(lastError);
    notifyStatus();
    return getStatus();
  }

  console.log(`[CameraOutput] starting pipeline: source=${source}, resolution=${width}x${height}@${fps}`);

  writerProcess = spawn(wPath, [String(width), String(height), String(fps)], {
    windowsHide: true,
    stdio: ['pipe', 'ignore', 'pipe'],
  });

  ffmpegProcess = spawn(ffmpegPath(), ffmpegArgs, {
    windowsHide: true,
    stdio: ['ignore', 'pipe', 'pipe'],
  });

  ffmpegProcess.stdout.pipe(writerProcess.stdin);

  const onError = (label) => (err) => {
    lastError = `${label} error: ${err.message}`;
    console.error('[CameraOutput]', lastError);
    stopPipeline();
  };

  writerProcess.on('error', onError('FrameWriter'));
  ffmpegProcess.on('error', onError('FFmpeg'));

  writerProcess.stderr.on('data', (chunk) => {
    console.log('[FrameWriter]', chunk.toString().trim());
  });

  ffmpegProcess.stderr.on('data', (chunk) => {
    const text = chunk.toString().trim();
    if (text && /error|failed/i.test(text)) {
      console.warn('[FFmpeg Log]', text);
    }
  });

  ffmpegProcess.on('exit', (code, signal) => {
    if (activeSource) {
      console.warn(`[CameraOutput] FFmpeg exited. code=${code}, signal=${signal}`);
      if (code !== 0 && code !== null) {
        lastError = `FFmpeg exited unexpectedly (code: ${code})`;
      }
    }
    if (writerProcess?.stdin) {
      try { writerProcess.stdin.end(); } catch (_) {}
    }
    ffmpegProcess = null;
    notifyStatus();
  });

  writerProcess.on('exit', (code, signal) => {
    if (activeSource) {
      console.warn(`[CameraOutput] FrameWriter exited. code=${code}, signal=${signal}`);
      if (code !== 0 && code !== null) {
        lastError = `FrameWriter exited (code: ${code})`;
      }
    }
    writerProcess = null;
    stopPipeline();
  });

  activeSource = source;
  notifyStatus();
  return getStatus();
}

function getStatus() {
  const check = checkFFmpegAvailable();
  return {
    initialized: true,
    virtualCamActive: Boolean(ffmpegProcess && writerProcess),
    source: activeSource,
    lastError,
    ffmpegPath: check.path,
    ffmpegAvailable: check.available,
  };
}

function setStatusCallback(cb) {
  statusCallback = cb;
}

function notifyStatus() {
  if (statusCallback) {
    statusCallback(getStatus());
  }
}

function startScreenSource({ monitorIndex = 0, width = DEFAULT_WIDTH, height = DEFAULT_HEIGHT, fps = DEFAULT_FPS } = {}) {
  const args = [
    '-hide_banner',
    '-loglevel', 'warning',
    '-f', 'gdigrab',
    '-framerate', String(fps),
    '-i', 'desktop',
    '-vf', scaleFilter(width, height),
    '-pix_fmt', 'bgr24',
    '-f', 'rawvideo',
    '-',
  ];
  return startPipeline('screen', args, { width, height, fps });
}

function startVideoFileSource({ filePath, loop = false, width = DEFAULT_WIDTH, height = DEFAULT_HEIGHT, fps = DEFAULT_FPS }) {
  if (!filePath) throw new Error('Missing video file path');

  const args = ['-hide_banner', '-loglevel', 'warning'];
  if (loop) {
    args.push('-stream_loop', '-1');
  }
  args.push(
    '-re',
    '-i', filePath,
    '-an',
    '-vf', scaleFilter(width, height),
    '-r', String(fps),
    '-pix_fmt', 'bgr24',
    '-f', 'rawvideo',
    '-',
  );
  return startPipeline(`file:${path.basename(filePath)}`, args, { width, height, fps });
}

function startRtmpSource({ url, width = DEFAULT_WIDTH, height = DEFAULT_HEIGHT, fps = DEFAULT_FPS }) {
  if (!url) throw new Error('Missing stream URL');

  const args = [
    '-hide_banner',
    '-loglevel', 'warning',
    '-re',
    '-i', url,
    '-an',
    '-vf', scaleFilter(width, height),
    '-r', String(fps),
    '-pix_fmt', 'bgr24',
    '-f', 'rawvideo',
    '-',
  ];
  return startPipeline(`rtmp:${url}`, args, { width, height, fps });
}

module.exports = {
  getStatus,
  setStatusCallback,
  startScreenSource,
  startVideoFileSource,
  startRtmpSource,
  stopPipeline,
  checkFFmpegAvailable,
};
