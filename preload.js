const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('api', {
  // System information
  getSystemInfo: () => ipcRenderer.invoke('get-system-info'),

  // Window controls
  minimize: () => ipcRenderer.send('window-minimize'),
  maximize: () => ipcRenderer.send('window-maximize'),
  close:    () => ipcRenderer.send('window-close'),

  // Virtual camera registration management
  vcamStatus:     () => ipcRenderer.invoke('vcam-status'),
  vcamStop:       () => ipcRenderer.invoke('vcam-stop'),
  vcamRegister:   () => ipcRenderer.invoke('vcam-register'),
  vcamUnregister: () => ipcRenderer.invoke('vcam-unregister'),

  // Video sources
  sourceScreen: (opts) => ipcRenderer.invoke('source-screen', opts),
  sourceFile:   (opts) => ipcRenderer.invoke('source-file',   opts),
  sourceRtmp:   (opts) => ipcRenderer.invoke('source-rtmp',   opts),

  // File picker dialog
  openFiles: () => ipcRenderer.invoke('dialog-open-files'),

  // Main-process events for virtual camera errors and status changes
  onVcamEvent: (cb) => ipcRenderer.on('vcam-event', (_e, data) => cb(data)),
});

