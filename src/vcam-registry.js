/**
 * vcam-registry.js
 * Handles registration and unregistration of the virtual camera DLLs (requires Administrator privileges).
 * Registers x64 and x86 versions of VincentVirtualCameraRuntime.dll via regsvr32.
 */
const path = require('path');
const { execFile } = require('child_process');
const { promisify } = require('util');

const execFileAsync = promisify(execFile);

// DLL path (relative to project root)
function dllPath(arch) {
  const sub = arch === 'x86' ? 'build-x86' : 'build';
  return path.join(__dirname, '..', 'native', 'virtual-camera', sub, 'Release', 'VincentVirtualCameraRuntime.dll');
}

// Run regsvr32 to register/unregister a DLL
async function regsvr32(dll, arch, unregister = false) {
  const regTool = arch === 'x86'
    ? path.join(process.env.SystemRoot, 'SysWOW64', 'regsvr32.exe')
    : path.join(process.env.SystemRoot, 'System32', 'regsvr32.exe');

  const args = ['/s'];
  if (unregister) args.push('/u');
  args.push(dll);

  return execFileAsync(regTool, args, { timeout: 15000 });
}

/**
 * Register virtual camera DLLs (x64 + x86)
 * Requires Administrator privileges
 */
async function registerCamera() {
  const x64 = dllPath('x64');
  const x86  = dllPath('x86');

  const errors = [];

  try {
    await regsvr32(x64, 'x64');
  } catch (e) {
    errors.push(`x64: ${e.message}`);
  }

  try {
    await regsvr32(x86, 'x86');
  } catch (e) {
    errors.push(`x86: ${e.message}`);
  }

  if (errors.length > 0) {
    throw new Error(`Registration failed partially: ${errors.join('; ')}`);
  }
  return { ok: true, message: 'vincent-native-visual-camera-v1 registered successfully (x64 + x86)' };
}

/**
 * Unregister virtual camera DLLs
 */
async function unregisterCamera() {
  const x64 = dllPath('x64');
  const x86  = dllPath('x86');
  try { await regsvr32(x64, 'x64', true); } catch (_) {}
  try { await regsvr32(x86, 'x86', true); } catch (_) {}
  return { ok: true, message: 'Virtual camera unregistered successfully' };
}

/**
 * Check if DLL files exist (does not check registration status)
 */
function dllExists() {
  const fs = require('fs');
  return fs.existsSync(dllPath('x64')) && fs.existsSync(dllPath('x86'));
}

module.exports = { registerCamera, unregisterCamera, dllExists, dllPath };
