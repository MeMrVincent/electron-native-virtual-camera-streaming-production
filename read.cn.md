# Vincent Virtual Camera Studio Production

Windows 专用的 Electron 正式版模板，可将屏幕采集、本地视频或网络流（RTMP/HLS/HTTP-FLV）推送到原生 DirectShow 虚拟摄像头，无需依赖 OBS。

本仓库是多品牌 production 版本。它通过 `config/brand.config.js`、`config/builder.config.js` 和 `scripts/pre-build.js` 将 demo 与 DIY 目标分离。如果只需要较小的单目标示例，请使用 demo 版本。

## 功能特性

- 原生 C++ DirectShow 虚拟摄像头过滤器。
- FFmpeg 与摄像头过滤器之间通过共享内存传递帧数据。
- 支持屏幕采集、本地视频播放列表和网络流输入模式。
- 内置等比例缩放保护，支持 pillarbox/letterbox 黑边处理，避免画面被拉伸。
- 支持英文、中文、日文界面页面。
- 支持多品牌构建目标，可隔离产品名、App ID、输出目录、摄像头名称和生成的 CLSID。

## 运行要求

- Windows 10/11。
- Node.js 和 npm。
- CMake 已加入 `PATH`。
- Visual Studio 2022 Build Tools，并安装 Desktop development with C++ 工作负载。
- 注册或注销虚拟摄像头驱动时需要管理员终端。
- 打包前，或运行依赖内置 FFmpeg 的推流输出前，需要将 FFmpeg 二进制文件放在 `vendor/ffmpeg/` 下。

推荐的 FFmpeg 目录结构：

```text
vendor/ffmpeg/bin/ffmpeg.exe
vendor/ffmpeg/bin/ffprobe.exe
```

FFmpeg 二进制文件已被 Git 忽略。发布安装包前，请确认 FFmpeg 的许可证与再分发条款。

## 快速开始

```powershell
npm ci
npm run check
npm run native:build
npm start
```

如需手动注册当前摄像头，请用管理员权限运行 PowerShell 或 `reg.bat`：

```powershell
npm run native:register
```

之后如需注销：

```powershell
npm run native:unregister
```

## 正式构建目标

pre-build 流程会重写 DirectShow 摄像头友好名称、生成隔离 GUID、重新构建 native 组件，然后启动 Electron Builder。

```powershell
# Demo 品牌，测试环境。输出：dist/test/demo/
npm run build-demo-test

# Demo 品牌，正式环境。输出：dist/prod/demo/
npm run build-demo-prod

# DIY 品牌，测试环境。输出：dist/test/diy/
npm run build-diy-test

# DIY 品牌，正式环境。输出：dist/prod/diy/
npm run build-diy-prod
```

品牌定义位于 `config/brand.config.js`。新增品牌时应在该文件中扩展，不要在应用各处硬编码名称。

## 项目结构

```text
main.js                  Electron 主进程与 IPC。
preload.js               安全的渲染进程桥接。
src/app.js               渲染进程 UI 逻辑。
src/camera-output.js     FFmpeg 进程管线控制器。
src/vcam-registry.js     DirectShow DLL 注册辅助模块。
config/brand.config.js   品牌、App ID、产品名和摄像头名称定义。
config/builder.config.js 动态 Electron Builder 配置。
scripts/pre-build.js     品牌感知的 native 重构建流程。
html/                    多语言 UI 页面与样式。
native/                  DirectShow DLL 与帧写入器的 C++ CMake 项目。
logo/                    品牌图标。
build/                   NSIS 安装器钩子。
vendor/ffmpeg/           本地 FFmpeg 二进制目录，不提交到 Git。
```

## 常见问题与自助修复

如果安装阶段误点 **“否”**，跳过了虚拟摄像头驱动注册，或被安全软件拦截，导致直播客户端中找不到摄像头，可按以下方式手动修复：

- 方法 A：右键桌面快捷方式，选择 **“打开文件所在的位置”**，进入安装目录后右键运行 `reg.bat`，选择 **“以管理员身份运行”**。
- 方法 B：在安装目录中以管理员身份打开 CMD/PowerShell，并执行：

```cmd
regsvr32.exe /s resources/native/virtual-camera/build/Release/VincentVirtualCameraRuntime.dll
regsvr32.exe /s resources/native/virtual-camera/build-x86/Release/VincentVirtualCameraRuntime.dll
```

## GitHub 发布注意事项

- 不要提交 `node_modules/`、`dist/`、生成的 DLL/EXE 文件、下载的 FFmpeg 二进制文件或签名证书。
- 每个品牌打包前都应从源码构建 native 产物。
- 建议在干净的 Windows 机器或虚拟机中测试每个品牌的安装包。
- 测试和正式 App ID 应保持不同，以便 QA 阶段可以安全共存安装。

## 许可证

MIT。详见 `LICENSE`。

## 关于代码

本项目代码由Codex和Google Antigravity共同协作完成。