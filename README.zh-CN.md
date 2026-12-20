![PaneDroid 拓屏，一个桌面，两块屏幕](assets/brand/banner.png)

[English](README.md) · **简体中文**

# PaneDroid 拓屏

把安卓手机或平板变成 Windows 11 的第二块屏幕。把聊天窗口、终端或笔记拖到手机上，电脑主屏就能留给手头的工作。

**0.1.4 开发者预览版** · 源码包 · 本地构建 Windows MSI 和安卓开发版 APK · Windows 11 x64 · Android 10 及以上

[版本记录](CHANGELOG.md) · [参与贡献](CONTRIBUTING.md) · [安全反馈](SECURITY.md) · [自动构建与校验](docs/ci.md)

> [!WARNING]
> **局域网模式明文传输屏幕画面，无需配对。** 能访问串流服务的其他设备可能看到你的扩展桌面。仅在可信、隔离的网络内使用，避免公共或共享 Wi-Fi，切勿将服务暴露到互联网。使用数据线时，请在电脑和手机上都选择 USB。

## 工作原理

在 Windows 的「设置 → 系统 → 屏幕」中，你可以单独排列这块副屏。手机显示扩展桌面的内容，操作仍由电脑的鼠标和键盘完成。当前版本不支持手机触摸回传或音频串流。

| 组件 | 功能 |
| --- | --- |
| Windows 主机 | IddCx 驱动创建虚拟显示器，DXGI 采集画面，Intel Quick Sync 或 NVIDIA NVENC 负责 H.264 硬件编码。 |
| 连接方式 | USB 使用 ADB 反向端口转发。局域网支持自动发现电脑，通过 TCP 直连。 |
| 安卓接收端 | MediaCodec 硬件解码，保持画面比例，断线后自动尝试重连。 |

## 从源码开始

源码包中不含可直接安装的 MSI 或 APK。Windows 端需 PowerShell 7、Visual Studio 桌面 C++ 工作负载、Windows SDK 和 .NET Framework 编译器。安卓端需 JDK 21、Android SDK Platform 35 和 Build Tools 36.0.0。首次构建需要联网，Gradle Wrapper 会获取依赖，无需预先填充缓存。

在源码根目录运行以下命令，详见[构建与验证说明](docs/build.md)。

```powershell
./android/build-app.ps1
./installer/build.ps1
```

## 首次使用

1. 退出旧托盘后运行 `dist/0.1.4/PaneDroid-Setup-0.1.4-x64.msi`。安装会升级同一账户的旧版 PaneDroid，若需保留旧版请在独立测试机使用。
2. 选择 **Virtual Display Driver 26.12.3**。如未安装，点「添加 VDD 驱动」，确认管理员提示，再点「驱动实测」。有原版驱动的电脑也可选择 ExtDisplayPhase0。
3. 手动安装 `android/app/build/outputs/apk/debug/app-debug.apk`，打开「PaneDroid 开发版」。默认选 USB。缺少 ADB 时请按界面教程自行配置。每次切换 Wi-Fi 均需确认风险。电脑通过 USB 优先启动手机上已安装的正式版。
4. 在 Windows 显示设置中确认两屏独立，拖动窗口到副屏。右键托盘可停止串流或退出。

![拓屏环境检测与驱动选择](assets/brand/windows-preview.png)

参阅[使用说明](docs/usage.md)、[0.1.4 签名与验证记录](docs/preview-0.1.4.md)和[代码签名政策 · Code signing policy](docs/code-signing.md)。此预览版的 MSI 未做发布签名。内含的第三方驱动包由上游签名，安装主程序不会自动添加系统驱动。

## 画面模式

| 分辨率 | 目标帧率 | 状态 |
| --- | --- | --- |
| 1920 × 1080 | 30 fps | 默认 |
| 1280 × 720 | 60 fps | 实验性 |
| 1920 × 1080 | 60 fps | 实验性 |

在 Redmi K20 Pro 上，两种实验性分辨率的 USB 合成视频回放均达到 59.64 fps。真实 Windows 桌面的 1080p 短测为 55.31 fps。屏幕到屏幕的延迟尚未实测。测试条件见 `docs/test-report.md`。

## 参与贡献

欢迎改进构建流程、反馈设备兼容性，或参与局域网配对和加密功能的开发。反馈问题时请附上显卡型号、Windows 与安卓版本、连接方式和分辨率。分享日志或截图前，请移除 IP 地址、设备序列号和私人画面。

## 开源许可

PaneDroid 原创代码采用 [MIT 许可证](LICENSE)。第三方组件保留各自的许可条款。

[第三方组件来源与许可](THIRD_PARTY_NOTICES.md)


