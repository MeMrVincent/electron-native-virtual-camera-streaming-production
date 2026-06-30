const { app, BrowserWindow, ipcMain, screen, desktopCapturer, dialog, globalShortcut } = require('electron');
const path = require('path');
const { execFileSync } = require('child_process');

process.on('uncaughtException', (err) => console.error('[Main] uncaught exception:', err.message, err.stack));
process.on('unhandledRejection', (reason) => console.error('[Main] unhandled rejection:', reason));

app.commandLine.appendSwitch('disable-features', 'WebRtcDesktopCapturerViaWgc,WebRtcDesktopCaptureEncoderCapture');

function isRunningAsAdmin() {
  try {
    execFileSync('net', ['session'], { stdio: 'ignore' });
    return true;
  } catch (_) {
    return false;
  }
}

const cameraOutput = require('./src/camera-output');
const vcamRegistry = require('./src/vcam-registry');

let mainWindow = null;

function createWindow() {
  const primaryDisplay = screen.getPrimaryDisplay();
  const { width, height } = primaryDisplay.workAreaSize;
  const windowWidth = Math.max(1024, Math.floor(width * 0.65));
  const windowHeight = Math.max(680, Math.floor(height * 0.7));

  mainWindow = new BrowserWindow({
    width: windowWidth,
    height: windowHeight,
    minWidth: 980,
    minHeight: 640,
    frame: false,
    titleBarStyle: 'hidden',
    backgroundColor: '#0a0a10',
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
    },
  });

  mainWindow.loadFile('index.html');

  mainWindow.webContents.session.setDisplayMediaRequestHandler(async (_request, callback) => {
    try {
      const sources = await desktopCapturer.getSources({
        types: ['screen'],
        thumbnailSize: { width: 0, height: 0 },
      });
      callback(sources.length > 0 ? { video: sources[0] } : {});
    } catch (error) {
      console.error('[DisplayMedia] failed to get screen sources:', error.message);
      callback({});
    }
  });

  cameraOutput.setStatusCallback((status) => {
    if (mainWindow && !mainWindow.isDestroyed()) {
      mainWindow.webContents.send('vcam-event', { type: 'status-change', status });
    }
  });
}

app.whenReady().then(() => {
  const adminMode = isRunningAsAdmin();
  console.log(`[Main] privilege: ${adminMode ? 'admin' : 'user'}`);

  createWindow();

  globalShortcut.register('CommandOrControl+Shift+I', () => {
    if (mainWindow && !mainWindow.isDestroyed()) {
      mainWindow.webContents.openDevTools();
    }
  });

  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});

app.on('will-quit', () => {
  try { cameraOutput.stopPipeline(); } catch (_) {}
  globalShortcut.unregisterAll();
});

ipcMain.on('window-minimize', () => mainWindow?.minimize());
ipcMain.on('window-maximize', () => {
  if (mainWindow?.isMaximized()) mainWindow.unmaximize();
  else mainWindow?.maximize();
});
ipcMain.on('window-close', () => mainWindow?.close());

ipcMain.handle('get-system-info', () => {
  const check = cameraOutput.checkFFmpegAvailable();
  return {
    electron: process.versions.electron,
    chrome: process.versions.chrome,
    node: process.versions.node,
    platform: process.platform,
    arch: process.arch,
    isAdmin: isRunningAsAdmin(),
    dllExists: vcamRegistry.dllExists(),
    ffmpegAvailable: check.available,
    ffmpegPath: check.path,
  };
});

ipcMain.handle('vcam-status', () => {
  try {
    return { ok: true, data: cameraOutput.getStatus() };
  } catch (e) {
    return { ok: false, error: e.message };
  }
});

ipcMain.handle('vcam-register', async () => {
  try {
    return await vcamRegistry.registerCamera();
  } catch (e) {
    return { ok: false, error: e.message };
  }
});

ipcMain.handle('vcam-unregister', async () => {
  try {
    return await vcamRegistry.unregisterCamera();
  } catch (e) {
    return { ok: false, error: e.message };
  }
});

ipcMain.handle('vcam-stop', () => {
  try {
    cameraOutput.stopPipeline();
    return { ok: true, data: cameraOutput.getStatus() };
  } catch (e) {
    return { ok: false, error: e.message };
  }
});

ipcMain.handle('source-screen', async (_, { monitorIndex = 0, width = 1280, height = 720 } = {}) => {
  try {
    const status = cameraOutput.startScreenSource({ monitorIndex, width, height });
    return { ok: true, data: status };
  } catch (e) {
    return { ok: false, error: e.message };
  }
});

ipcMain.handle('source-file', async (_, { filePath, loop = false }) => {
  try {
    const status = cameraOutput.startVideoFileSource({ filePath, loop });
    return { ok: true, data: status };
  } catch (e) {
    return { ok: false, error: e.message };
  }
});

ipcMain.handle('source-rtmp', async (_, { url }) => {
  try {
    const status = cameraOutput.startRtmpSource({ url });
    return { ok: true, data: status };
  } catch (e) {
    return { ok: false, error: e.message };
  }
});

ipcMain.handle('dialog-open-files', async () => {
  if (!mainWindow) return [];
  const result = await dialog.showOpenDialog(mainWindow, {
    title: 'Select local video files',
    filters: [
      { name: 'Video files', extensions: ['mp4', 'mov', 'avi', 'mkv', 'flv', 'ts', 'wmv', 'webm'] },
    ],
    properties: ['openFile', 'multiSelections'],
  });
  return result.canceled ? [] : result.filePaths;
});
