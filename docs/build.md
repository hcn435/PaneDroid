# PaneDroid 构建说明

## 主程序与 VDD 安装包

在 Windows 11 x64 上准备带 C++ 工作负载的 Visual Studio、Windows SDK、.NET Framework 4.x 编译器和 PowerShell 7。在源码根目录执行 `./installer/build.ps1`。

脚本编译串流服务、设备程序、采集探针、托盘与启动器，下载并校验固定版本的 WiX 和 Virtual Display Driver x64，生成 dist/0.1.4/PaneDroid-Setup-0.1.4-x64.msi 与 ICE-report.txt。官方驱动归档也可按原名放在 build/vdd/。构建使用 64 位的 Windows Installer 运行固定 WiX 验证规则，失败时停止。

本地自签测试使用 ./installer/build.ps1 -LocalSign。它在当前用户个人证书库创建或复用 PaneDroid Local Test 证书，使用 Windows SDK SignTool 签署项目的 5 个 EXE 和 MSI，并用固定版本的 osslsigncode 独立验签。输出单独保存在 dist/0.1.4-local-test。不要向用户分发，不要导入受信任根。两种 MSI 的产品标识相同，安装会升级旧版 PaneDroid。如需保留已安装版本，请只在干净的虚拟机中试装。

对已构建的本项目 MSI 复查可用 ./installer/validate-ice.ps1 -Msi <本项目生成的安装包路径> -Report <报告路径>。ICE 会在 Windows Installer 会话中执行校验代码，请勿传入第三方提供的 MSI。

运行 MSI 后通过桌面入口选择驱动。单独运行旧版启动脚本或托盘会绕过驱动选择界面。请用 PaneDroid.exe 进入。

## 整理 0.1.4 预览包

本机维护者在完成 Windows 和 Android 构建后，可运行 ./installer/package-preview.ps1 整理预览候选 ZIP。该脚本核对安装包哈希、ICE 规则数和安卓签名记录，只收录明确列出的文件，生成 SHA256SUMS.txt 并回读压缩包。公开发布前还需维护者确认。

本地签名测试版单独运行 ./installer/package-preview.ps1 -LocalSign 打包，仅供开发者验签。该 ZIP 保留本地测试公钥和两份校验报告，禁止公开分发。

## 安卓开发版

只需安装 JDK 21、Android SDK Platform 35 和 Build Tools 36.0.0。可设置 ANDROID_HOME 指向 SDK。默认位置为 %LOCALAPPDATA%\Android\Sdk。首次构建通过 Gradle Wrapper 9.4.1 获取固定版本的工具和依赖，需要访问 Gradle 官方分发站、Google Maven 和 Maven Central。下载中断时先检查网络，再重试原命令。若哈希持续不一致，请停止并对照官方校验值，切勿跳过校验或改用明文源。可以直接用 Android Studio 打开 android 目录。Gradle 分发包和 wrapper JAR 均有 SHA-256 校验。

在源码根目录运行以下命令。

```powershell
./android/build-app.ps1
./android/build-app.ps1 -Variant release
./android/gradlew.bat -p android :app:lintDebug
```

- 开发版在 `android/app/build/outputs/apk/debug/app-debug.apk`，使用开发密钥和独立 ID `io.github.hcn435.panedroid.dev`。
- 发行构建在 `android/app/build/outputs/apk/release/app-release-unsigned.apk`。此文件尚未签名，不可直接分发。正式签名由维护者单独完成。
- 两种构建都检查应用 ID、启动入口、ZIP 对齐和内置许可。首次完整下载后可添加 `-Offline` 复用已缓存依赖。`./android/package-app.ps1` 兼容旧命令，会把开发版复制到 `android/build/extdisplay.apk`。
- SDK 目标为 35，最低系统 Android 10（API 29）。应用内的「开源许可」可离线阅读。手机端仍由使用者手动安装。

## 本机验证与源码归档

```powershell
./scripts/test-connection-policy.ps1
./scripts/run-cpp-tests.ps1
./scripts/pack-source.ps1
```

前两项不安装软件、不访问手机、不发起串流。源码脚本只收录 `scripts/source-files.txt` 中的文件，校验 Gradle Wrapper、拒绝凭据与临时文件，回读 ZIP 核对每个文件。默认在项目上级生成 `PaneDroid-0.1.4-source.zip`。如文件已存在，使用 `-Output` 指定新的 ZIP 路径。添加新源文件后请同步更新清单。安装程序构建会核对内嵌文件并跑 ICE。不要用生产电脑进行安装卸载回归。

## Android 维护者签名与备份

使用 PowerShell 7、JDK 21 和前述 Android 依赖。已有正式密钥的维护者可运行 ./android/release.ps1。更新版本时同时设置 -Version 和递增的 -Code。正式版使用 io.github.hcn435.panedroid，独立保留测试包 local.extdisplay。证书指纹写入 android/release-cert.sha256。签名后用 apksigner 显式验证 v2 与 v3，同时检查唯一签名人、证书指纹、应用 ID、版本、启动入口和文件对齐。

签名密钥和受 Windows 当前用户保护的密码保存在 %LOCALAPPDATA%\PaneDroid-Signing。不要把该目录、任何私钥或备份发给他人。另一台电脑或系统重装后可能无法解密现有密码。不要为了重建正式包而生成新密钥。

1. 在当前机器上双击 android/backup-key.cmd，输入仓库以外、离线介质上的新文件路径，例如 E:\PaneDroid-backup.p12。按提示在本机输入两次独立强密码，至少 16 个可打印英文字符、数字或符号。将密码与备份分开保管。
2. 工具检查证书指纹和私钥，并保留 panedroid-release 别名。仅在显示成功后妥善保存离线备份。
3. 在没有现有签名材料的新 Windows 账户中，运行 ./android/backup-key.ps1 -Mode Restore -Path E:\PaneDroid-backup.p12，输入离线密码。脚本验证指纹并用新账户保护独立随机密码，拒绝覆盖已有密钥。
4. 在新机器上重建 APK，核对 Android-verification.txt 中的证书指纹与历史发布一致。保留旧机器的原密钥直至验证完成。

其他开发者可构建隔离的开发版 APK。独立分支如果需要自己的发布身份，应改用独立应用 ID、证书指纹和密钥存储位置。签名政策见 [Code signing policy](code-signing.md)。

## 以下为原版 ExtDisplayPhase0 的开发者记录

使用随包 VDD 的用户无需执行以下驱动构建、证书配置或硬件探针步骤。请勿为安装普通预览版降低系统安全设置。

## Windows 虚拟屏

依赖 Visual Studio x64 C++ Build Tools、Python 3 和工作区内的微软 SDK/WDK NuGet 包 `10.0.28000.3231`。将 `Microsoft.Windows.SDK.CPP`、`Microsoft.Windows.SDK.CPP.x64`、`Microsoft.Windows.WDK.x64` 的包内容分别放到 `build/toolchain/microsoft.windows.sdk.cpp`、`build/toolchain/microsoft.windows.sdk.cpp.x64`、`build/toolchain/microsoft.windows.wdk.x64`。把固定提交的 `LICENSE` 与 `video/IndirectDisplay/IddSampleDriver/` 按原相对位置放到 `build/upstream/`。 [微软示例的固定提交](https://github.com/microsoft/Windows-driver-samples/tree/d5569c08aa2818c6240744bb47a00f67f20fdb54/video/IndirectDisplay) · [微软 WDK NuGet 文档](https://learn.microsoft.com/en-us/windows-hardware/drivers/install-the-wdk-using-nuget)

运行 `scripts\build-phase0-driver.cmd`。产物在 `build\phase0-driver`。驱动 INF、DLL 和 CAT 位于 `package`，软件设备工具为 `ExtDisplayPhase0Device.exe`。构建会重建未签名 CAT。驱动使用一个无 EDID 的虚拟监视器，固定容器 ID，在驱动侧公布 1920×1080@60 Hz 和 1280×720@60 Hz。

测试机器使用独立的代码签名证书签署 CAT。记录证书指纹与 `pnputil /add-driver` 的发布名后再进行实机测试。需要管理员权限在本机受信任根和受信任发布者证书存储中信任该测试证书，并通过 `pnputil /add-driver` 将项目 INF 入库。`ExtDisplayPhase0Device.exe` 在管理员交互会话中创建临时软件设备，按 Enter 释放。项目驱动包入库与设备成功启动是两项独立验收。若启动因签名策略受阻，先记录设备问题代码和 Code Integrity 事件。

卸载时先结束设备工具。使用 `pnputil /enum-drivers` 确认本次发布名归属于 `ExtDisplayPhase0.inf`，再以该发布名执行 `pnputil /delete-driver`。从两个证书存储移除本次新增的证书指纹。系统启动配置若在测试前后有差异，按测试日志恢复。

## Windows 抓帧探针

从 x64 Native Tools Command Prompt 在 `server\probes` 下构建并枚举。

```bat
cl /nologo /W4 /EHsc /std:c++17 capture_display.cpp /link d3d11.lib dxgi.lib
capture_display.exe --list
```

确认虚拟屏的 GDI 名称后，用 `capture_display.exe DISPLAY_DEVICE OUTPUT.bmp` 抓取。活动扩展屏上放置带独特标记的测试窗口，同时在主屏放置不同标记。截图需要包含扩展屏标记，且主屏标记不出现在图中。记录实际适配器 LUID、输出名称和尺寸。若虚拟屏在 DXGI 中缺失或抓帧失败，按规格验证 WGC 以及 IddCx swap chain 路径。

## 协议与 TLS 测试

`protocol/test-wire.ps1` 编译并运行 Windows C++ 与 Android Kotlin 的协议、会话、配对、重连和计时测试，并启动 Python TLS 测试服务验证 Kotlin 客户端。`protocol/test_schannel_fixture.py` 用临时 PFX 运行 Windows 原生 Schannel 服务与 Kotlin 客户端的回环测试。该原生服务需要能访问 Windows 系统凭证服务的交互式用户会话；受限沙箱会话会返回 `SEC_E_NO_CREDENTIALS`。测试使用临时证书，结束即删除。

## 硬编与硬解探针

编译及实机日志见 `test-report.md`。`scripts/test-live-encoder.cmd` 验证 Annex B 封装和异步硬件 MFT 输出。Phase 0 使用静态样片验证 H.264 与 SurfaceView 输出，运行中的网络和桌面延迟在串流阶段测量。




