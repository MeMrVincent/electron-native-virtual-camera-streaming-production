# Vincent Virtual Camera Studio Production

Windows 専用の Electron production テンプレートです。画面キャプチャ、ローカル動画、またはネットワークストリーム（RTMP/HLS/HTTP-FLV）を、OBS に依存せず原生 DirectShow 仮想カメラへ出力できます。

このリポジトリはマルチブランド対応の production 版です。`config/brand.config.js`、`config/builder.config.js`、`scripts/pre-build.js` により demo と DIY ターゲットを分離しています。小さな単一ターゲットの例だけが必要な場合は demo 版を使用してください。

## 機能

- 原生 C++ DirectShow 仮想カメラフィルター。
- FFmpeg とカメラフィルター間の共有メモリフレームパイプライン。
- 画面キャプチャ、ローカル動画プレイリスト、ネットワークストリーム入力に対応。
- pillarbox/letterbox によるアスペクト比保護で、映像の引き伸ばしを防止。
- 英語、中国語、日本語の UI ページ。
- 製品名、App ID、出力フォルダー、カメラ名、生成 CLSID を分離できるマルチブランドビルドターゲット。

## 必要環境

- Windows 10/11。
- Node.js と npm。
- `PATH` 上で利用できる CMake。
- Desktop development with C++ ワークロードを含む Visual Studio 2022 Build Tools。
- カメラドライバの登録/登録解除には管理者権限の端末が必要です。
- パッケージング前、またはバンドル FFmpeg に依存するストリーム出力を実行する前に、FFmpeg バイナリを `vendor/ffmpeg/` に配置してください。

推奨 FFmpeg 配置：

```text
vendor/ffmpeg/bin/ffmpeg.exe
vendor/ffmpeg/bin/ffprobe.exe
```

FFmpeg バイナリは Git では意図的に無視されています。インストーラーを配布する前に、FFmpeg のライセンスおよび再配布条件を確認してください。

## クイックスタート

```powershell
npm ci
npm run check
npm run native:build
npm start
```

現在のカメラを手動登録する場合は、PowerShell または `reg.bat` を管理者として実行してください：

```powershell
npm run native:register
```

後で登録解除する場合：

```powershell
npm run native:unregister
```

## Production ビルドターゲット

pre-build パイプラインは、DirectShow カメラの表示名を書き換え、分離された GUID を生成し、native コンポーネントを再ビルドしてから Electron Builder を起動します。

```powershell
# Demo ブランド、テスト環境。出力：dist/test/demo/
npm run build-demo-test

# Demo ブランド、本番環境。出力：dist/prod/demo/
npm run build-demo-prod

# DIY ブランド、テスト環境。出力：dist/test/diy/
npm run build-diy-test

# DIY ブランド、本番環境。出力：dist/prod/diy/
npm run build-diy-prod
```

ブランド定義は `config/brand.config.js` にあります。新しいブランドを追加する場合は、アプリ内に名前をハードコードせず、このファイルで拡張してください。

## プロジェクト構成

```text
main.js                  Electron メインプロセスと IPC。
preload.js               安全なレンダラーブリッジ。
src/app.js               レンダラー UI ロジック。
src/camera-output.js     FFmpeg プロセスパイプライン制御。
src/vcam-registry.js     DirectShow DLL 登録ヘルパー。
config/brand.config.js   ブランド、App ID、製品名、カメラ名の定義。
config/builder.config.js 動的 Electron Builder 設定。
scripts/pre-build.js     ブランド対応の native 再ビルド処理。
html/                    多言語 UI ページとスタイル。
native/                  DirectShow DLL とフレームライターの C++ CMake プロジェクト。
logo/                    ブランドアイコン。
build/                   NSIS インストーラーフック。
vendor/ffmpeg/           ローカル FFmpeg バイナリ用ディレクトリ。Git にはコミットしません。
```

## FAQ と手動復旧

インストール時に誤って **「いいえ」** を選択して仮想カメラドライバ登録をスキップした場合、またはセキュリティソフトによって登録がブロックされた場合は、以下の方法で手動登録できます：

- 方法 A：デスクトップのショートカットを右クリックし、**「ファイルの場所を開く」** を選択します。インストール先で `reg.bat` を右クリックし、**「管理者として実行」** を選択してください。
- 方法 B：インストール先ディレクトリで管理者権限の CMD/PowerShell を開き、以下を実行します：

```cmd
regsvr32.exe /s resources/native/virtual-camera/build/Release/VincentVirtualCameraRuntime.dll
regsvr32.exe /s resources/native/virtual-camera/build-x86/Release/VincentVirtualCameraRuntime.dll
```

## GitHub リリース時の注意

- `node_modules/`、`dist/`、生成された DLL/EXE、ダウンロードした FFmpeg バイナリ、署名証明書はコミットしないでください。
- ブランドごとに、パッケージング前に native 成果物をソースからビルドしてください。
- クリーンな Windows 環境または VM で、各ブランドのインストーラーをテストしてください。
- QA 中に安全に共存インストールできるよう、テスト環境と本番環境の App ID は分離してください。

## ライセンス

MIT。詳細は `LICENSE` を参照してください。

## コードについて

本プロジェクトは、CodexとGoogle Antigravityの共同開発により完成しました。
