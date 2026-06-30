/**
 * src/app.js
 * Renderer process main logic: playlist, tabs, window control, preview, streaming, and driver registration.
 */

// ─── DOM Elements ───────────────────────────────────────────────────────────
const previewVideo     = document.getElementById('preview-video');
const previewOverlay   = document.getElementById('preview-overlay');
const previewBadge     = document.getElementById('preview-badge');

const vcamDot          = document.getElementById('vcam-dot');
const vcamStatusText   = document.getElementById('vcam-status-text');
const sourceStatusText = document.getElementById('source-status-text');
const sysAdminText     = document.getElementById('sys-admin-text');
const sysFfmpegText    = document.getElementById('sys-ffmpeg-text');

const btnStartScreen   = document.getElementById('btn-start-screen');
const btnStartFile     = document.getElementById('btn-start-file');
const btnStartRtmp     = document.getElementById('btn-start-rtmp');
const btnStopAll       = document.getElementById('btn-stop-all');

const btnAddFiles      = document.getElementById('btn-add-files');
const btnClearPlaylist = document.getElementById('btn-clear-playlist');
const playlistArea     = document.getElementById('playlist-area');
const playlistEl       = document.getElementById('playlist');
const playlistEmpty    = document.getElementById('playlist-empty');
const chkLoop          = document.getElementById('chk-loop');
const rtmpUrlInput     = document.getElementById('rtmp-url');

const toastContainer   = document.getElementById('toast-container');

// ─── Global State ───────────────────────────────────────────────────────────
let playlist = [];          // Structure: [{ path, name }]
let currentIndex = -1;      // Index of currently playing video file
let isStreaming = false;
let previewStream = null;
let sysInfo = null;

// ─── Toast Notifications ────────────────────────────────────────────────────
function showToast(message, type = 'info') {
  const toast = document.createElement('div');
  toast.className = `toast ${type}`;
  
  let icon = 'ℹ️';
  if (type === 'success') icon = '✅';
  if (type === 'error') icon = '❌';

  toast.innerHTML = `
    <span>${icon}</span>
    <span class="toast-msg">${message}</span>
  `;
  toastContainer.appendChild(toast);

  setTimeout(() => {
    toast.style.opacity = '0';
    toast.style.transform = 'translateX(50px)';
    setTimeout(() => toast.remove(), 300);
  }, 4000);
}

// ─── Initialization ─────────────────────────────────────────────────────────
(async function init() {
  // Titlebar window controls
  document.getElementById('btn-minimize').addEventListener('click', () => window.api.minimize());
  document.getElementById('btn-maximize').addEventListener('click', () => window.api.maximize());
  document.getElementById('btn-close').addEventListener('click', () => window.api.close());

  // Initialize environment settings
  await refreshSystemInfo();

  // Tab switching
  document.getElementById('source-tabs').addEventListener('click', (e) => {
    const btn = e.target.closest('.tab');
    if (!btn) return;
    switchTab(btn.dataset.tab);
  });

  // Stream start/stop event listeners
  btnStartScreen.addEventListener('click', startScreenPush);
  btnStartFile.addEventListener('click', startFilePush);
  btnStartRtmp.addEventListener('click', startRtmpPush);
  btnStopAll.addEventListener('click', stopAllPush);

  // Playlist action events
  btnAddFiles.addEventListener('click', addFiles);
  btnClearPlaylist.addEventListener('click', clearPlaylist);

  // Register drag & drop file upload
  setupDragAndDrop();

  // Listen for stream pipeline status change notifications from main process
  window.api.onVcamEvent(({ type, status }) => {
    if (type === 'status-change') {
      updateUIStatus(status);
    }
  });

  // Synchronize real camera hardware state every 3 seconds (polling)
  setInterval(syncVcamStatus, 3000);
})();

// ─── System Environment & Privileges ────────────────────────────────────────
async function refreshSystemInfo() {
  try {
    sysInfo = await window.api.getSystemInfo();
    
    // Render privilege status
    if (sysInfo.isAdmin) {
      sysAdminText.textContent = 'Admin Privileged';
      sysAdminText.style.color = 'var(--success)';
    } else {
      sysAdminText.textContent = 'Standard User';
      sysAdminText.style.color = 'var(--warning)';
    }

    // Render FFmpeg status
    if (sysInfo.ffmpegAvailable) {
      sysFfmpegText.textContent = 'FFmpeg Ready';
      sysFfmpegText.style.color = 'var(--success)';
    } else {
      sysFfmpegText.textContent = 'FFmpeg Missing';
      sysFfmpegText.style.color = 'var(--danger)';
      showToast('No valid FFmpeg detected! Streaming is unavailable. Please install FFmpeg and configure environment PATH.', 'error');
    }

  } catch (e) {
    console.error('Failed to refresh system status:', e);
  }
}

// ─── Tab Navigation switching ───────────────────────────────────────────────
function switchTab(tabName) {
  if (isStreaming) {
    showToast('Streaming is active. Please stop the current stream before switching tabs.', 'info');
    return;
  }
  document.querySelectorAll('.tab').forEach(t => t.classList.toggle('active', t.dataset.tab === tabName));
  document.querySelectorAll('.tab-content').forEach(c => {
    c.classList.toggle('active', c.id === `content-${tabName}`);
  });
}



// ─── Screen Capture Streaming Logic ─────────────────────────────────────────
async function startScreenPush() {
  if (!sysInfo?.ffmpegAvailable) {
    showToast('FFmpeg not detected. Please install and configure.', 'error');
    return;
  }
  const resolutionRadio = document.querySelector('input[name="resolution"]:checked');
  const [w, h] = resolutionRadio.value.split('x').map(Number);

  setButtonsLoading(true);
  try {
    const res = await window.api.sourceScreen({ monitorIndex: 0, width: w, height: h });
    if (!res.ok) throw new Error(res.error);

    showToast('Screen stream started successfully', 'success');
    await startDesktopPreview();
  } catch (e) {
    showToast(`Failed to start stream: ${e.message}`, 'error');
    setButtonsLoading(false);
  }
}

// ─── Local Video Playlist Streaming Logic ───────────────────────────────────
async function startFilePush() {
  if (playlist.length === 0) {
    showToast('Please add video files to the playlist first.', 'info');
    return;
  }
  currentIndex = 0;
  await playVideoItem(currentIndex);
}

async function playVideoItem(index) {
  if (index < 0 || index >= playlist.length) {
    if (chkLoop.checked && playlist.length > 0) {
      currentIndex = 0;
      await playVideoItem(0);
    } else {
      stopAllPush();
      showToast('Playlist playback finished', 'info');
    }
    return;
  }

  const item = playlist[index];
  currentIndex = index;
  renderPlaylistUI();

  setButtonsLoading(true);
  try {
    const res = await window.api.sourceFile({ filePath: item.path, loop: false });
    if (!res.ok) throw new Error(res.error);

    showToast(`Playing: ${item.name}`, 'success');
    
    // Local Preview: directly show the video file for a smoother visual preview experience
    previewVideo.srcObject = null;
    previewVideo.src = `file:///${item.path.replace(/\\/g, '/')}`;
    previewVideo.loop = false;
    
    // Play next item automatically when current ends
    previewVideo.onended = async () => {
      console.log('Video item finished, playing next...');
      await playVideoItem(currentIndex + 1);
    };

    previewVideo.onerror = (e) => {
      console.error('Video playback error, skipping:', e);
      playVideoItem(currentIndex + 1);
    };

    await previewVideo.play().catch(err => console.warn('Autoplay blocked:', err));
    previewOverlay.classList.add('hidden');
    
  } catch (e) {
    showToast(`Failed to start file stream: ${e.message}`, 'error');
    setButtonsLoading(false);
  }
}

// ─── RTMP/HLS Stream Ingestion Logic ────────────────────────────────────────
async function startRtmpPush() {
  const url = rtmpUrlInput.value.trim();
  if (!url) {
    showToast('Please input a valid stream source URL.', 'warning');
    rtmpUrlInput.focus();
    return;
  }

  setButtonsLoading(true);
  try {
    const res = await window.api.sourceRtmp({ url });
    if (!res.ok) throw new Error(res.error);

    showToast('Stream ingestion started successfully', 'success');
    
    // Stream is ingested on the backend; front-end uses placeholders for preview.
    previewOverlay.classList.add('hidden');
    previewVideo.srcObject = null;
    previewVideo.src = ''; 
    // Render ingestion source status
    sourceStatusText.textContent = `Ingestion Source: ${url}`;
  } catch (e) {
    showToast(`Failed to connect source stream: ${e.message}`, 'error');
    setButtonsLoading(false);
  }
}

// ─── Stop Streaming Pipeline ────────────────────────────────────────────────
async function stopAllPush() {
  stopDesktopPreview();
  previewVideo.src = '';
  previewVideo.onended = null;
  previewVideo.onerror = null;

  try {
    await window.api.vcamStop();
    showToast('Streaming pipeline stopped', 'info');
  } catch (e) {
    console.error('Stop stream failed:', e);
  }
  
  isStreaming = false;
  setButtonsLoading(false);
  previewOverlay.classList.remove('hidden');
}

// ─── Status Updates & Polling ───────────────────────────────────────────────
async function syncVcamStatus() {
  try {
    const res = await window.api.vcamStatus();
    if (res.ok) {
      updateUIStatus(res.data);
    }
  } catch (e) {
    console.error('Sync status error:', e);
  }
}

function updateUIStatus(status) {
  isStreaming = status.virtualCamActive;

  // Status Indicator Dot
  vcamDot.classList.toggle('active', isStreaming);
  vcamStatusText.textContent = isStreaming ? 'Pipeline Active (Streaming)' : 'Inactive';
  
  // Preview Badge
  previewBadge.style.display = isStreaming ? 'flex' : 'none';
  btnStopAll.disabled = !isStreaming;

  // Enable/Disable configs based on active streaming state
  btnStartScreen.disabled = isStreaming;
  btnStartFile.disabled   = isStreaming || playlist.length === 0;
  btnStartRtmp.disabled   = isStreaming;

  if (isStreaming) {
    if (status.source) {
      sourceStatusText.textContent = status.source;
    }
  } else {
    sourceStatusText.textContent = 'No Video Source Selected';
    if (!previewVideo.src && !previewStream) {
      previewOverlay.classList.remove('hidden');
    }
  }

  // Processing Pipeline Errors
  if (status.lastError) {
    showToast(`Stream exception: ${status.lastError}`, 'error');
    stopAllPush();
  }
}

function setButtonsLoading(loading) {
  const btns = [btnStartScreen, btnStartFile, btnStartRtmp];
  btns.forEach(b => {
    b.disabled = loading;
    b.style.opacity = loading ? '0.6' : '1';
  });
}

// ─── Front-end Screen Capture Preview (Desktop Share API) ───────────────────
async function startDesktopPreview() {
  try {
    previewStream = await navigator.mediaDevices.getDisplayMedia({
      video: { frameRate: 30, width: 1280, height: 720 },
      audio: false,
    });
    previewVideo.srcObject = previewStream;
    previewVideo.src = '';
    await previewVideo.play();
    previewOverlay.classList.add('hidden');

    // Detect OS desktop-share "Stop sharing" event to auto-stop backend streaming
    previewStream.getVideoTracks()[0]?.addEventListener('ended', () => {
      console.log('User terminated screen capture via OS share panel');
      stopAllPush();
    });
  } catch (e) {
    console.warn('Failed to obtain front-end desktop preview (does not affect backend streaming):', e.message);
    
    // Show a descriptive status placeholder under elevated Admin mode instead of a black empty container
    previewOverlay.classList.remove('hidden');
    previewOverlay.innerHTML = `
      <div class="preview-placeholder">
        <svg width="48" height="48" viewBox="0 0 24 24" fill="none" stroke="var(--success)" stroke-width="2" style="margin-bottom: 8px;">
          <polyline points="20 6 9 17 4 12"></polyline>
        </svg>
        <p style="color: var(--success); font-weight: 700; font-size: 14px;">Virtual camera is successfully streaming in the background</p>
        <p style="font-size: 11px; color: var(--text-muted); margin-top: 6px; max-width: 320px; line-height: 1.5; margin-left: auto; margin-right: auto;">
          Due to Windows Administrator isolation restrictions, front-end "window preview" cannot be generated locally. This does NOT affect external clients (Taobao, Douyin, OBS) from capturing the camera.
        </p>
      </div>
    `;
  }
}

function stopDesktopPreview() {
  if (previewStream) {
    previewStream.getTracks().forEach(track => track.stop());
    previewStream = null;
  }
  previewVideo.srcObject = null;
}

// ─── Playlist Data Actions ──────────────────────────────────────────────────
async function addFiles() {
  try {
    const paths = await window.api.openFiles();
    if (!paths || paths.length === 0) return;
    
    paths.forEach(p => {
      const name = p.split(/[\\/]/).pop();
      // Avoid duplicate additions
      if (!playlist.find(item => item.path === p)) {
        playlist.push({ path: p, name });
      }
    });

    renderPlaylistUI();
    showToast(`Successfully added ${paths.length} video file(s)`, 'success');
  } catch (e) {
    showToast(`Failed to add video files: ${e.message}`, 'error');
  }
}

function clearPlaylist() {
  playlist = [];
  currentIndex = -1;
  renderPlaylistUI();
  showToast('Playlist cleared', 'info');
}

function removePlaylistItem(idx, e) {
  e.stopPropagation();
  playlist.splice(idx, 1);
  if (currentIndex >= playlist.length) {
    currentIndex = playlist.length - 1;
  }
  renderPlaylistUI();
}

function renderPlaylistUI() {
  const hasItems = playlist.length > 0;
  playlistEmpty.style.display = hasItems ? 'none' : 'flex';
  playlistEl.style.display = hasItems ? 'flex' : 'none';
  
  // Enable play controls only when not currently streaming
  btnStartFile.disabled = isStreaming || !hasItems;

  if (!hasItems) {
    playlistEl.innerHTML = '';
    return;
  }

  playlistEl.innerHTML = '';
  playlist.forEach((item, i) => {
    const li = document.createElement('li');
    li.className = `playlist-item ${i === currentIndex ? 'active' : ''}`;
    li.innerHTML = `
      <span class="playlist-item-name" title="${item.path}">${i + 1}. ${item.name}</span>
      <button class="playlist-item-del" data-index="${i}">×</button>
    `;
    
    // Click item to trigger playback
    li.querySelector('.playlist-item-name').addEventListener('click', () => {
      if (isStreaming) {
        showToast('Streaming is active. Please stop the current stream to switch files.', 'info');
        return;
      }
      playVideoItem(i);
    });

    li.querySelector('.playlist-item-del').addEventListener('click', (event) => {
      removePlaylistItem(i, event);
    });

    playlistEl.appendChild(li);
  });
}

// ─── Drag and Drop Upload Control ───────────────────────────────────────────
function setupDragAndDrop() {
  playlistArea.addEventListener('dragover', (e) => {
    e.preventDefault();
    playlistArea.classList.add('dragover');
  });

  playlistArea.addEventListener('dragleave', () => {
    playlistArea.classList.remove('dragover');
  });

  playlistArea.addEventListener('drop', (e) => {
    e.preventDefault();
    playlistArea.classList.remove('dragover');

    const files = Array.from(e.dataTransfer.files);
    // Filter supported video format suffixes
    const videoExtensions = ['.mp4', '.mov', '.avi', '.mkv', '.flv', '.ts', '.wmv', '.webm'];
    let addedCount = 0;

    files.forEach(f => {
      const ext = f.name.substring(f.name.lastIndexOf('.')).toLowerCase();
      if (videoExtensions.includes(ext)) {
        if (!playlist.find(item => item.path === f.path)) {
          playlist.push({ path: f.path, name: f.name });
          addedCount++;
        }
      }
    });

    if (addedCount > 0) {
      renderPlaylistUI();
      showToast(`Successfully drag-added ${addedCount} video file(s)`, 'success');
    } else {
      showToast('No valid video files detected.', 'warning');
    }
  });
}
