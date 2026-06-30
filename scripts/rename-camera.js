/**
 * scripts/rename-camera.js
 * One-click virtual camera friendly renaming and C++ driver recompilation tool.
 * 
 * Usage: node scripts/rename-camera.js "Your-New-Camera-Name"
 */
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { exec } = require('child_process');

const newName = process.argv[2]?.trim();
if (!newName) {
  console.error('\n❌ Error: Please specify the new camera friendly name!');
  console.log('Usage example: node scripts/rename-camera.js "My-Custom-Camera-v1"\n');
  process.exit(1);
}

const rootDir = path.join(__dirname, '..');

// 1. Generate unique C++ COM CLSID/GUID dynamically
function generateClsid() {
  const uuid = crypto.randomUUID(); // e.g. "5e16a100-8c16-4d5e-a164-9b715316a37d"
  const parts = uuid.split('-');
  const d1 = '0x' + parts[0];
  const d2 = '0x' + parts[1];
  const d3 = '0x' + parts[2];
  
  const d4Raw = parts[3] + parts[4];
  const d4Bytes = [];
  for (let i = 0; i < d4Raw.length; i += 2) {
    d4Bytes.push('0x' + d4Raw.substring(i, i + 2));
  }
  
  return {
    uuid: uuid.toUpperCase(),
    cppBlock: `static const CLSID CLSID_VincentVirtualCamera = {\n    ${d1}, ${d2}, ${d3},\n    { ${d4Bytes.join(', ')} }\n};`
  };
}

const clsid = generateClsid();
console.log(`\n🔑 Generating unique device CLSID: {${clsid.uuid}}`);
console.log(`🏷️  New camera friendly name: "${newName}"`);

// 2. Modify relevant source/config files in a pipeline
try {
  // A. Modify the device CLSID and friendly name in C++ driver source code
  const cppPath = path.join(rootDir, 'native', 'virtual-camera', 'src', 'VincentVirtualCamera.cpp');
  let cppContent = fs.readFileSync(cppPath, 'utf8');
  
  // Regex match and replace CLSID definition block
  cppContent = cppContent.replace(
    /static\s+const\s+CLSID\s+CLSID_VincentVirtualCamera\s+=\s+\{[\s\S]*?\};/,
    clsid.cppBlock
  );
  // Regex match and replace filter name
  cppContent = cppContent.replace(
    /static\s+const\s+wchar_t\*\s+kFilterName\s+=\s+L".*?";/,
    `static const wchar_t* kFilterName = L"${newName}";`
  );
  fs.writeFileSync(cppPath, cppContent, 'utf8');
  console.log('✅ Modified VincentVirtualCamera.cpp device properties');

  // B. Update HTML templates under html/ directory to show the new name
  const htmlFiles = [
    path.join(rootDir, 'html', 'cn.html'),
    path.join(rootDir, 'html', 'en.html'),
    path.join(rootDir, 'html', 'jp.html')
  ];
  htmlFiles.forEach(htmlPath => {
    if (fs.existsSync(htmlPath)) {
      let htmlContent = fs.readFileSync(htmlPath, 'utf8');
      htmlContent = htmlContent.replace(
        /<div\s+class="vcam-name"\s+id="vcam-device-name">.*?<\/div>/,
        `<div class="vcam-name" id="vcam-device-name">${newName}</div>`
      );
      fs.writeFileSync(htmlPath, htmlContent, 'utf8');
      console.log(`✅ Modified ${path.basename(htmlPath)} UI text`);
    }
  });

  // C. Update package.json productName property
  const pkgPath = path.join(rootDir, 'package.json');
  let pkgContent = fs.readFileSync(pkgPath, 'utf8');
  pkgContent = pkgContent.replace(
    /"productName":\s*".*?"/,
    `"productName": "${newName} Studio"`
  );
  fs.writeFileSync(pkgPath, pkgContent, 'utf8');
  console.log('✅ Modified package.json productName');

} catch (err) {
  console.error('❌ Failed to modify source files:', err.message);
  process.exit(1);
}

// 3. Trigger automatic native compilation and DLL registration
console.log('\n🔨 Recompiling and registering native components automatically, please wait...');
const compileCmd = `powershell -ExecutionPolicy Bypass -Command "& { Remove-Item -Force 'native/virtual-camera/build/Release/VincentVirtualCameraRuntime.dll' -ErrorAction SilentlyContinue; .\\scripts\\build-native.ps1; .\\scripts\\register-vcam.ps1 }"`;

exec(compileCmd, { cwd: rootDir }, (err, stdout, stderr) => {
  if (err) {
    console.error('\n❌ Recompilation or registration failed. Please run reg.bat manually in Administrator terminal.');
    console.error(stderr || err.message);
    process.exit(1);
  }
  console.log(stdout);
  console.log('🎉=======================================================');
  console.log('  [SUCCESS] Your virtual camera has been renamed and registered successfully!');
  console.log(`  New Device Name: "${newName}"`);
  console.log('  Now you can run "npm start" to launch the application.');
  console.log('=======================================================🎉\n');
});
