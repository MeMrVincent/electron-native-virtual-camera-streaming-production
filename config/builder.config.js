/**
 * config/builder.config.js
 * Dynamic packaging configuration selected by APP_BRAND and NODE_ENV.
 */
const path = require('path');

const brand = process.env.APP_BRAND || 'diy';
const env = process.env.NODE_ENV || 'prod';
const version = '1.0.0';

const isProdEnv = env === 'prod';

const BRANDS = require('./brand.config.js');
const opts = BRANDS[brand] || BRANDS.diy;

// Adjust the product name and App ID dynamically; test builds get a suffix.
const finalProductName = isProdEnv ? opts.productName : `${opts.productName} - Test`;
const finalAppId = isProdEnv ? opts.appId : `${opts.appId}.test`;

module.exports = {
  appId: finalAppId,
  productName: finalProductName,
  buildVersion: version,
  copyright: `${opts.author} @ 2026`,
  directories: {
    output: `dist/${env}/${opts.name}/`
  },
  // Package core files while excluding intermediate C++ build artifacts.
  files: [
    "**/*",
    "!native/virtual-camera/build/**/*.obj",
    "!native/virtual-camera/build/**/*.tlog",
    "!native/virtual-camera/build-x86/**/*.obj",
    "!native/virtual-camera/build-x86/**/*.tlog",
    "!native/media-service/build/**/*.obj",
    "!native/media-service/build/**/*.tlog"
  ],
  extraResources: [
    {
      "from": "native/",
      "to": "native/",
      "filter": [
        "**/VincentVirtualCameraRuntime.dll",
        "**/VincentFrameWriter.exe"
      ]
    },
    {
      "from": "vendor/ffmpeg/",
      "to": "vendor/ffmpeg/",
      "filter": [
        "**/*"
      ]
    }
  ],
  win: {
    icon: `./logo/${opts.name}.ico`,
    requestedExecutionLevel: 'highestAvailable',
    target: [
      {
        target: 'nsis',
        arch: ['x64']
      }
    ]
  },
  nsis: {
    oneClick: false,
    allowElevation: true,
    allowToChangeInstallationDirectory: true,
    perMachine: true,
    include: "build/installer.nsh"
  }
};
