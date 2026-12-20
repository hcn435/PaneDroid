![PaneDroid — One desktop. Two screens.](assets/brand/banner.png)

**English** · [简体中文](README.zh-CN.md)

# PaneDroid

Turn an Android phone or tablet into a second monitor for Windows 11. Drag a chat window, a terminal or your notes onto the Android screen and keep your main display free.

**0.1.4 developer preview** · Source distribution · Build Windows MSI and Android APK locally · Windows 11 x64 · Android 10+

[Changelog](CHANGELOG.md) · [Contributing](CONTRIBUTING.md) · [Security](SECURITY.md) · [Build checks](docs/ci.md)

> [!WARNING]
> **LAN mode sends your screen in plain text without pairing.** Anyone who can reach the service may be able to view your extended desktop. Use only a trusted, isolated network. Avoid public or shared Wi-Fi and never expose the service to the internet. For a wired session, select USB on both devices.

## How it works

Windows sees a separate display that you can arrange in **Settings → System → Display**. The phone shows the contents of that display. Keep using the PC mouse and keyboard. Touch input and audio streaming are outside this preview.

| Component | What it does |
| --- | --- |
| Windows host | An IddCx virtual display driver creates the desktop. DXGI captures frames and Intel Quick Sync or NVIDIA NVENC encodes H.264 video. |
| Connection | USB uses ADB reverse forwarding. LAN uses local discovery and a direct TCP connection. |
| Android receiver | MediaCodec decodes the video in hardware. The app preserves the desktop aspect ratio and reconnects after interruptions. |

## Build from source

Use Windows 11 x64 with PowerShell 7, the Visual Studio C++ desktop tools, Windows SDK and .NET Framework compiler. For Android, install JDK 21 and Android SDK Platform 35 with Build Tools 36.0.0. The Gradle wrapper downloads the pinned distribution and resolves dependencies on first use. The Windows build downloads the pinned driver package and WiX.

```powershell
./android/build-app.ps1
./installer/build.ps1
```

The source archive contains no installer, application signing key or prebuilt APK. See [build and verification](docs/build.md) for offline builds, outputs and tests.

## First run

1. Exit any old tray application. The new MSI upgrades an existing preview. Use a separate test machine to retain it. Install `dist/0.1.4/PaneDroid-Setup-0.1.4-x64.msi` and open **PaneDroid** from the desktop or Start menu.
2. Select **Virtual Display Driver 26.12.3**. If needed, click **添加 VDD 驱动** to add the bundled driver with administrator approval. Click **驱动实测** to test the display. Existing development machines can still select ExtDisplayPhase0.
3. Manually install `android/app/build/outputs/apk/debug/app-debug.apk` and open **PaneDroid 开发版**. USB is the default. Set up ADB manually and authorize your own PC. Every switch to Wi-Fi requires confirmation. The PC prefers the release client over the developer client when both are installed.
4. Check the display arrangement in Windows and drag a window to the second display. Right-click the tray icon to stop the stream or exit.

![Windows driver selection and connection modes](assets/brand/windows-preview.png)

The preview MSI is unsigned. Never install a local testing certificate. See our [Code signing policy](docs/code-signing.md) and [0.1.4 verification notes](docs/preview-0.1.4.md). The optional third-party driver has its own signed catalog. Installing the app does not add the driver automatically. See the [Chinese setup guide](docs/usage.md) and [0.1.2 hardware test notes](docs/preview-0.1.2.md).

## Video modes

| Resolution | Target | Status |
| --- | --- | --- |
| 1920 × 1080 | 30 fps | Default |
| 1280 × 720 | 60 fps | Experimental |
| 1920 × 1080 | 60 fps | Experimental |

On a Redmi K20 Pro, synthetic USB playback reached 59.64 fps at both experimental resolutions. A short live 1080p desktop test reached 55.31 fps. End-to-end latency has yet to be measured. See `docs/test-report.md` for test conditions.

## Contributing

Useful first contributions include reproducible builds, device compatibility reports and authenticated, encrypted LAN connections. When reporting a problem, include the GPU, Windows and Android versions, connection mode and resolution. Remove IP addresses, device serials and private screen content from logs and screenshots.

## License

PaneDroid's original code is available under the [MIT License](LICENSE). Third-party components retain their own licenses.

[Third-party notices and licenses](THIRD_PARTY_NOTICES.md)


