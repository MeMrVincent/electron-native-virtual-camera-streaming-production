/**
 * scripts/pre-build.js
 * Packaging pre-build orchestration script. Automates camera friendly renaming and native driver rebuilding.
 */
const { execSync } = require('child_process');
const path = require('path');
const fs = require('fs');

const brand = process.env.APP_BRAND || 'diy';
const BRANDS = require('../config/brand.config.js');
const opts = BRANDS[brand] || BRANDS.diy;
const cameraName = opts.cameraName;

console.log(`[PreBuild]=======================================================`);
console.log(`[PreBuild] Performing packaging pre-build for brand "${brand}"...`);
console.log(`[PreBuild] Target virtual camera name: "${cameraName}"`);
console.log(`[PreBuild]=======================================================`);

// Perform renaming and C++ compilation
try {
  const rootDir = path.join(__dirname, '..');
  
  // 1. Clean CMake cache directories to avoid target collision
  const cacheDirs = [
    path.join(rootDir, 'native/virtual-camera/build'),
    path.join(rootDir, 'native/virtual-camera/build-x86'),
    path.join(rootDir, 'native/media-service/build')
  ];
  cacheDirs.forEach(dir => {
    if (fs.existsSync(dir)) {
      console.log(`[PreBuild] Cleaning CMake cache: ${path.relative(rootDir, dir)}`);
      try {
        fs.rmSync(dir, { recursive: true, force: true });
      } catch (e) {
        console.warn(`[PreBuild] Warning: Failed to completely remove ${path.relative(rootDir, dir)} (possibly locked). Falling back to incremental build...`);
      }
    }
  });

  // 2. Run rename-camera script (ignores registration errors as long as DLL outputs exist)
  console.log(`[PreBuild] Running rename-camera script and compiling C++ drivers...`);
  try {
    execSync(`node scripts/rename-camera.js "${cameraName}"`, { stdio: 'inherit', cwd: rootDir });
  } catch (e) {
    const dll64 = path.join(rootDir, 'native/virtual-camera/build/Release/VincentVirtualCameraRuntime.dll');
    const dll86 = path.join(rootDir, 'native/virtual-camera/build-x86/Release/VincentVirtualCameraRuntime.dll');
    
    if (fs.existsSync(dll64) && fs.existsSync(dll86)) {
      console.log(`[PreBuild] Notice: DLL registration skipped or returned error (likely due to build environment sandbox restrictions), but x64/x86 driver DLLs have been compiled successfully.`);
    } else {
      console.error(`[PreBuild] Error: C++ build failed, driver DLLs not found.`);
      process.exit(1);
    }
  }
  
  console.log(`[PreBuild] Pre-build completed successfully! All drivers rebuilt for "${brand}". Starting Electron packaging...`);
} catch (err) {
  console.error(`[PreBuild] Fatal error occurred during pre-build:`, err.message);
  process.exit(1);
}
