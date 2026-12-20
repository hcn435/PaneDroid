# 历史实机验收记录

以下是早期 ExtDisplay 原型的测试结果。局域网地址、设备序列号和本机驱动发布名已替换为示例值。历史 TLS 与配对试验不代表当前串流已加密。0.1.4 的局域网画面仍为明文且无需配对。请在可信的隔离网络中测试。

## Phase 0 · 2026-12-05 · 通过

| 项目 | 结果 | 证据 |
| --- | --- | --- |
| Windows 构建工具 | 可用 | Visual Studio 18 Community，MSVC 14.51.36231，Windows SDK 10.0.26100.0。 |
| Android 构建工具 | 部分可用 | Microsoft JDK 21，Android SDK 包含 android-35、android-36.1 和 platform-tools。 |
| H.264 硬编枚举与实际编码 | 通过 | 硬件 MFT 枚举 3 个候选，1 个 NVIDIA 和 2 个 Intel Quick Sync 条目。`encode_avc_clip.exe` 核对实际选用的编码转换具有硬件 URL 属性并退出 0。成品 MP4 有 1920×1080@30 的 120 个样本，1 个同步样本，AVC profile_idc 66、约束字节 `0x40`、Level 4.0，包含 SPS/PPS。硬件 URL `AA243E5D-2F73-48c7-97F7-F6FA17651651` 与 Intel Quick Sync Video H.264 Encoder MFT 的两个枚举条目一致，具体适配器 LUID 尚待核对。样片 3,750,107 字节，SHA-256 `273d66d5ebddf9dec49cabc91566527a1962ad5ffd2b0c9d94564c1c940f5c09`。此样片用于手机解码探针，串流 GOP 和 D3D11 输入尚待验证。 |
| IddCx 驱动构建与打包 | 通过 | Windows 11 23H2（22631.6199）。项目内脚本使用官方 WDK/SDK NuGet `10.0.28000.3231`、MSVC 14.51 和微软示例提交 `d5569c08aa2818c6240744bb47a00f67f20fdb54`，编译项目的单屏 UMDF DLL 和设备启动工具。`dumpbin` 确认 DLL 导出 `FxDriverEntryUm`。`Inf2Cat /os:10_NI_X64` 生成 CAT，0 错误、0 警告。MSBuild 的 VS 平台工具集仍缺失，构建脚本直接调用工作区工具。 |
| IddCx 签名与设备启动 | 通过 | SignTool 导入 PFX 返回 `0x80090010`，使用进程内临时密钥生成并校验 CMS 签名，随后通过用户批准的 UAC 将证书加入本机 Root 和 TrustedPublisher 并入库。前两版出现 Code 31，恢复原样例的 `IddCx0102` 服务名并补上 WDK 的 UMDF 2.25 编译宏后，0.1.0.2（`oemNN.inf`）在 `SWD\\ExtDisplayPhase0\\ExtDisplayPhase0` 上实测 `Started`。未修改启动配置。前两版 `oemNN.inf` 和 `oemNN.inf` 仍在驱动库。测试软件设备随进程退出断开。 |
| Windows 独立扩展与 WGC 抓帧 | 通过 | Windows 初始把两个显示目标映射到同一源。`SetDisplayConfig` 切换扩展返回 0 后，主屏在 `(0,0)`，虚拟屏使用独立 LUID 且位于 `(2560,0)`。WGC 仅在项目虚拟屏上绘制并抓取已知双色标记，依次通过 1920×1080、1280×720、1920×1080 三次验证，模式切换请求均为 60 Hz 且返回成功。输出 BMP 另行复核像素。DXGI 在独立扩展模式也枚举出虚拟屏，端到端抓帧通过的是 WGC 路径。 |
| Android 实机连接与 Root | 通过 | ADB 识别 Redmi K20 Pro Premium Edition，Android 11（API 30）。`su -c id` 返回 `uid=0(root)`，上下文 `u:r:magisk:s0`。用户授权后通过 Magisk 安装测试 APK，普通 USB 安装曾返回 `INSTALL_FAILED_USER_RESTRICTED`。 |
| Android AVC 硬解与显示 | 通过 | 2026-12-05 20:42，测试 Activity 启动成功。`Decoder=OMX.qcom.video.decoder.avc hardware=true`。`PASS decoded=120 rendered=114 early=19 late=214`。120 为输出帧数，114 为实际收到的渲染回调数。PixelCopy 比对 SurfaceView 前后画面，中心亮度由 19 变为 214。 |
| USB、路由器 Wi-Fi、第三设备热点 | 待验证 | Phase 1 测试分别记录配对、首帧、持续播放与重连。 |

MSVC 探针位于 `server/probes/hardware_encoder_inventory.cpp`。在 x64 Native Tools Command Prompt 的该目录下执行：

```bat
cl /nologo /W4 /EHsc /std:c++17 hardware_encoder_inventory.cpp /link mfplat.lib mfuuid.lib ole32.lib
hardware_encoder_inventory.exe
cl /nologo /W4 /EHsc /std:c++17 encode_avc_clip.cpp /link mfplat.lib mfuuid.lib mfreadwrite.lib ole32.lib
encode_avc_clip.exe phase0-avc.mp4
```

Android 探针在 `android/probes/avc/`。构建需要 JDK 21、Android SDK Platform 35 和 Build Tools 36.0.0。`build.ps1` 生成仅供测试的签名 APK。该主机限制直接执行 `.ps1`，本次由 `javac`、`d8`、`aapt2`、`jar`、`zipalign` 和 `apksigner` 逐步完成，最终签名检查退出码 0。探针用独立 Java Activity，正式 Android 客户端按规格使用 Kotlin。

```text
Decoder=OMX.qcom.video.decoder.avc hardware=true
PASS decoded=120 rendered=114 early=19 late=214
```

测试样片验证本机生成的 AVC 可在手机上硬解并显示，端到端串流延迟需在 Phase 1 测量。

Windows 原始证据保存在 `build/phase0-driver/mode-switch.log`。独立校验的 WGC 位图为 `phase0-wgc-1920x1080.bmp`（SHA-256 `b1a54dcb5133d4231f31c45e434258b14416d3f1e76904b0e9daa6e66484f805`）与 `phase0-wgc-1280x720.bmp`（SHA-256 `c8d44a8a087f15d149c3cd8c4dcf51df8877c6968bddfa232856c834871817d9`）。两张位图的左右采样点均匹配测试窗口。测试结束后恢复为一块已连接的主屏。

## Phase 1 · 2026-12-05 · 通过（性能长跑除外）

- Windows C++17 与 Android Kotlin 2.2.10 协议层已实现固定头、消息长度检查、基础负载校验和读写。两端编译均启用警告即错误。
- `protocol/test-wire.ps1` 执行通过。两端分别通过 7 条正常消息逐字节往返、13 条非法或截断向量，以及分片、粘包、错误协议版本和错误 SPS NAL 类型检查。长度为 `0xffffffff` 的报头在负载分配前拒绝。
- C++ 与 Kotlin 会话状态测试均通过。验证 HELLO 方向、格式确认、每代首帧必须为 IDR、拒绝旧代视频，以及切换后忽略交叉传输中滞留的旧代关键帧请求。
- Windows C++ 配对状态单元测试通过，包括错误凭证、失败后限速、未提交凭证重连、配对过期、确认后使配对码失效，以及恢复已保存凭证。Windows 端证书与凭证持久化尚未接入。
- Android Kotlin TLS 客户端在 Windows JVM 与独立 Python TLS 测试服务组成的真实回环套接字测试中通过。错误叶证书 SHA-256 指纹在 TLS 握手时拒绝，正确指纹下使用 TLS 1.2 成功交换 HELLO、HELLO_ACK、FORMAT_READY、首个 IDR 测试报文。此轮使用测试报文与回环套接字，仍需实测 Android 设备到正式 Windows 服务。
- Windows 直接调用异步硬件 MFT，按 30 fps 输入 90 帧合成 NV12，并取回 90 个 1920×1080 Annex B 样本。Intel Quick Sync 输出 86 个普通切片和 4 个 IDR，位于第 0、30、45、75 帧。第 45 帧由 `CODECAPI_AVEncVideoForceKeyFrame` 请求。检测 SPS、PPS、Constrained Baseline、Level 4.0，编码输出顺序与输入一致。NVIDIA 候选激活返回 `0x8000FFFF`，已自动尝试其他硬件候选。`scripts/test-live-encoder.cmd` 提供可重复的编译与测试入口，验证 Annex B 混合起始码、长度前缀格式及 4 条异常样本。两次合成帧的生产至 MFT 输出 P50 约 16.1 ms、P95 16.8–16.9 ms、最大 59.7–62.0 ms，含事件轮询开销，独立于实际桌面、网络及手机显示延迟。
- 虚拟扩展屏至硬编通过实机验证。独立输出位于主屏右侧，1920×1080。仅在该副屏显示按时变化的全屏标记。DXGI 在对应适配器抓取桌面纹理，经 CPU BGRA→NV12 转换后由 Intel Quick Sync 输出 1080p30 和 1280×720 两档码流。两档均取回 90 帧，含 4 个 IDR 和主动请求的第 45 帧。`scripts/inspect_h264.py` 按规范解析 SPS 并独立确认两档分辨率、90 个 VCL 帧、4 个 IDR、Constrained Baseline。1080p 码流 SHA-256 `807c5a3f81bea84005e2207d6c8963ca5a1aa79efd7b857250ac6438ae3a36c8`；720p 缩放码流 SHA-256 `9cf0b68887a869923497642a7c37b12d7bb4124b4a08a492d0219011682a8f99`。临时虚拟屏已退出。
- 像素转换单元测试在 AddressSanitizer 下通过，覆盖有限范围 BT.709、2560×1600 到 1280×720 缩放、带填充行距和 5 类非法输入。
- 可复用异步硬件编码器类测试通过：90 帧顺序一致、第 45 帧按请求出 IDR、SPS/PPS 齐全、收尾后拒绝输入、拒绝短缓冲和非法模式。合成帧提交到取回编码输出 P50 约 3.2–4.8 ms、P95 约 5.3–5.8 ms。虚拟屏 1080p 采集到取回编码输出 P50 约 3.0 ms、P95 约 21.8 ms；720p 缩放 P50 约 2.7 ms、P95 约 21.8 ms。
- 早先的探针只把 IDR 写入码流文件，86 个普通切片丢失。已修复为写入全部访问单元，并加入独立码流解析校验。GPU BGRA→NV12 路径仍待验证。
- Windows 原生 Schannel 服务及回环测试程序以 MSVC `/W4 /WX` 编译通过。在当前 DSH 沙箱会话中 `AcquireCredentialsHandleW` 返回 `0x8009030E`（`SEC_E_NO_CREDENTIALS`），普通导入、CNG 导入及内存证书标志均复现，该会话此前用 `curl` 访问 HTTPS 也返回同一错误。获用户批准后，在交互式管理员会话中用临时 PFX 运行同一测试：Windows 原生 Schannel 服务与 Kotlin 客户端完成 TLS 1.2 握手、拒绝错误叶证书 SHA-256 指纹（服务端 `0x80090327`），并交换 HELLO、HELLO_ACK、FORMAT_READY 与首个 IDR。正式服务必须运行在能访问系统凭证服务的交互式用户会话，Phase 2 托盘启动时需实测。
- Windows 侧单调时钟会话计时通过测试：HELLO 与 FORMAT_READY 各 5 秒截止、2 秒心跳、6 秒无消息超时，心跳不会延长格式确认期限。跨端协议及 Python 测试服务的 TLS 回环复测仍通过。
- Windows 配对会话测试通过：拒绝手机未声明的初始分辨率，首次配对确认前只允许心跳，收到 `FORMAT_READY` 后才持久化凭证并进入流式阶段，确认前断线可凭暂存凭证重连，已保存凭证不会再次下发。
- Android 接收会话在真实 TLS 回环中通过，顺序为解码器配置、首次配对时持久化凭证、发送 `FORMAT_READY`、读取首个 IDR。自动重连按 1、2、5、10 秒退避，之后每 10 秒，自断线起最多 5 分钟，收到首个 IDR 后重置。
- 正式 Windows 服务已实现并以 MSVC `/W4 /WX` 编译通过：Schannel TLS 1.2 监听、临时 PFX 证书加载、SHA-256 指纹输出、随机配对码、格式协商、DXGI 采集、异步硬件编码、协议封帧和会话计时。参数校验拒绝缺参、非法地址和未知选项。
- 端到端回环通过。管理员交互会话中启动虚拟扩展屏和正式服务，Kotlin 接收端经 TLS 完成配对、格式确认，并收到 90 帧 1920×1080@30 码流、3 个 IDR、1 个心跳，共约 4.4 MB。时间戳单调不减，IDR 帧带 Annex B 起始码。服务确认 `Pairing committed for this client` 并报告使用 Intel Quick Sync。
- 沙箱会话无法访问 Windows 凭证服务：Schannel 凭证、BCrypt 原语提供者和 `curl` HTTPS 均失败。服务改为用 Crypt32 计算证书指纹、用 `RtlGenRandom` 生成配对密钥，在交互式管理员会话中运行正常。Phase 2 托盘启动需实测该会话要求。
- Redmi K20 Pro Premium Edition（Android 11）经第三设备热点与电脑组成局域网，实测手机 `192.0.2.10`、电脑 `192.0.2.11`，双向 ping 通，手机到电脑往返约 13 ms。
- 实机串流通过。Windows 服务在 `192.0.2.11:27183` 监听，Redmi 完成 TLS 配对、格式确认和硬解显示。20.4 秒观察期提交 614 帧、解码 611 帧、释放到显示 611 帧、解码错误 0，使用 `OMX.qcom.video.decoder.avc`，每秒稳定约 30 帧。服务确认 `Pairing committed for this client`，期间未出现协议超时。测试结束时服务关闭，手机按退避重连。
- 手机截图证实画面真实上屏。截图为 2340×1080，显示 Windows 任务栏、搜索框、时钟与日期，左上角为客户端"重连中"状态层。`SurfaceFlinger` 确认 `SurfaceView - local.extdisplay` 存在，`DisplayActivity` 处于 resumed 状态。
- `presented` 计数为 0。`OnFrameRenderedListener` 在该解码器上未触发回调，因此该计数不能用于判断上屏；上屏以截图和 SurfaceFlinger 图层为证。`renderedFrames` 旧口径只统计关键帧输出，已改为 `displayedFrames`（释放到显示的帧）。
- 修复三处实机发现的缺陷：APK 缺少 Kotlin 运行时导致启动崩溃；客户端只在收到服务端心跳时回复，导致服务端 6 秒超时；服务端只在两帧之间读取已缓冲记录，收不到手机心跳，改为先轮询 socket。
- USB 通道实机串流通过。`adb -s DEVICE_SERIAL reverse --no-rebind tcp:27183 tcp:27183` 建立 `UsbFfs tcp:27183 tcp:27183` 映射，电脑服务仅监听 `127.0.0.1:27183`。手机侧 `nc 127.0.0.1 27183` 连接成功（`NC_EXIT=0`），服务端收到连接并按 TLS 预期拒绝裸连接。手机客户端经同一映射完成 TLS 配对与硬解显示，20.4 秒提交 620 帧、解码 617 帧、释放到显示 617 帧、错误 0，使用 `OMX.qcom.video.decoder.avc`，约 30 fps。USB 与热点共用同一协议和客户端代码，仅连接地址不同。
- 断线自动重连通过。服务中断 8 秒后重启，手机凭已保存凭证自动恢复，未重新配对。中断前显示 35 帧，恢复后继续显示 548 帧、错误 0、约 30 fps。服务端凭证文件 `paired-credential.bin` 在配对确认后写入，重启时加载。
- 修复重连暴露的缺陷：服务此前每次启动都生成新配对码，已配对手机持旧凭证无法通过认证。现已增加 `--credential-file`，凭据仅授予当前用户并剥离继承权限。
- 固定 1080p30 为当前配置。退回后实测 19.3 秒收到 596 帧、显示 590 帧、丢帧 3（0.5%）、解码错误 0、稳定 30 fps。60 fps 试验期间引入的软件缓冲队列、后台排空线程、采集器 `pollUpdate`/`copyLatest`/`resize` 和 `--allow-60` 已全部移除。
- 固定 1080p60 曾实测：服务端按 60 fps 采集、编码并发送（300 帧 5 秒、600 帧 10 秒，Intel Quick Sync 输出 AVC Level 4.2），手机端只能提交约一半帧，稳定在约 32 fps，60 fps 显示未达成。
- 60 fps 丢帧的根因已定位：手机解码器输入缓冲区固定为 4 个，单帧解码加呈现约 30 ms，无法在 16.7 ms 内完成。先后尝试四种方案——去掉 `KEY_LOW_LATENCY`、改非阻塞提交、改为后台排空线程、增加 8 帧软件缓冲队列——缓冲区数量与最终提交率均未变化（最近一轮 600 帧全部入队，解码器仍只消费 324 帧），说明这是该硬件在 1080p60 下的上限。厂商 `media_codecs_performance.xml` 声明的 `OMX.qcom.video.decoder.avc` 1080p 约 250 fps 是纯解码峰值，不含 Surface 呈现。
- 手机屏幕为 1080×2340、唯一模式 60 Hz（`dumpsys display` 的 `supportedModes [{id=1, fps=60.000004}]`），呈现侧不是瓶颈。
- 稳定性测试未完成，不计入通过项。用户取消了 30 分钟测试，取消前实际运行约 3 分 45 秒，显示 6689 帧、约 30 fps、电池温度约 30.7°C，日志中的 2 次中断出现在测试结束服务关闭时。更早的 2 分钟短跑显示 3724 帧、0 次中断。完整 30 分钟与 2 小时稳定性仍待验证。
- 端到端延迟测量通过（USB 通道，1920×1080@30）。30 秒流完整跑完：服务端发 900 帧、收到 19 条客户端消息，手机收到 900 帧、提交 900 帧、显示 899 帧、丢帧 0、解码错误 0。帧间隔抖动（接收间隔减发送间隔，无需时钟同步）p50 −0.11 ms、p95 9.29 ms、最大 41.65 ms，样本 899。关键帧请求往返时延 p50 114.46 ms、最大 126.10 ms，样本 5。
- 延迟测量暴露并修复了一处协议缺陷：服务端 `TlsMessageReader::tryRead` 在报头读全后，若负载跨多个 TLS 记录只到了一部分，会抛 `TLS stream ended inside a message payload` 并断开连接，导致流在约 1 秒内中断。现改为缓存部分消息，等数据到齐再返回；修复后 900 帧流完整跑满 30 秒。

## Phase 2 · 2026-12-06 · 功能通过（长跑与 RNDIS 未验证）

本阶段功能项全部实现并实机验证：托盘启停与状态、配对码显示、登录提权自启、虚拟屏创建与退出、USB 与局域网两条链路、硬编硬解、断线重连、断流清屏、状态层自动隐藏、锁屏停止发送、画面宽高比，以及 6 个 C++ 单元套件回归。未完成项：2 小时场景性能长跑（用户取消）、RNDIS 启用与回退（需设备变更批准）、相机法屏幕到屏幕延迟。

- Windows 托盘以 .NET Framework 4.8 `csc` 编译通过（`scripts/build-tray.ps1`）。功能：创建并复用本地 TLS 证书（OpenSSL 生成，SHA-256 指纹经 Crypt32 计算）、枚举可用 IPv4 与非主屏输出、启动时先拉起虚拟屏设备再启动串流服务、状态与配对码显示、启停、地址与虚拟屏切换、登录自启。
- 托盘产物位于 `build/tray`：`ExtDisplayTray.exe` 与同目录的 `extdisplay-server.exe`、`ExtDisplayPhase0Device.exe`、`capture_wgc.exe`，按相对路径拉起依赖。托盘内服务与 `build/stream` 版本 SHA-256 一致，未使用过期二进制。
- 安装 .NET SDK 不是必要条件；改用系统自带的 .NET Framework 编译器，避免新增工具链依赖。
- 托盘端到端自检通过（`--selftest`，与菜单同一 `StreamService.Start` 路径）：创建虚拟屏、启动服务、报告配对码，状态依次为 Creating display → Starting → Waiting for pairing → Listening；停止后虚拟屏退出，`capture_wgc --list` 只剩 `\\.\DISPLAY1`。
- 托盘驱动的完整串流链路通过（`--selftest-hold`）：托盘创建 `\\.\DISPLAY109` 并监听 `192.0.2.11:27183`，Redmi 经局域网连接后 25.5 秒收到 764 帧、显示 759 帧、丢帧 0、错误 0，状态推进到 Paired and streaming。
- 托盘必须提权运行。非管理员会话创建虚拟屏返回 `0x80070005`，托盘报 `Virtual display did not appear`。
- USB 通道只映射到回环地址，托盘按规格绑定局域网 IPv4，因此 USB 需连 `127.0.0.1`、Wi‑Fi 用局域网地址，两者不能混用。
- 自检暴露并修复两处缺陷：证书与凭证原先写入 `%LOCALAPPDATA%\ExtDisplay` 被 ACL 拒绝，改为写入程序目录下的 `state`；OpenSSL 参数 `-subj "/CN=ExtDisplay Local"` 含空格未加引号导致参数被拆散，改为无空格主题名并对路径按需加引号。
- 登录自启改为计划任务并验证通过。托盘需要提权令牌，原先写 `HKCU\...\Run` 会在登录时以非提权方式启动并失败。新增 `tray/LoginStart.cs`，改用 `schtasks /create /sc onlogon /rl highest`：实测任务 XML 报 `RunLevel=HighestAvailable`、`LogonType=InteractiveToken`，删除同样成功。
- 断流清屏通过（规格第 39 行）。串流中截图 2340×1080、3.86 MB；停止服务后降为 15 KB，画面纯黑并显示状态层，进程存活、无崩溃、未退回桌面；重连后恢复可见，状态层 3 秒后自动隐藏。
- 清屏修复一处真实缺陷：最初用 `SurfaceHolder.lockCanvas` 涂黑，在 MediaCodec 持有 surface 缓冲队列时抛 `IllegalMonitorStateException` 使应用被杀；改为隐藏 SurfaceView 露出黑色背景。
- 锁屏检测已实现并验证。`server/src/session/desktop_state.cpp` 用 `OpenInputDesktop` 只读探测，比较输入桌面名称与进程所在桌面；不可访问时停止采集与发帧、保持心跳，恢复时请求关键帧再续传。实测解锁 `accessible=1`，执行 `LockWorkStation` 后检测到 `accessible=0`。
- 画面宽高比已修正。此前 `MATCH_PARENT` 铺满 2340×1080 面板而码流为 1920×1080，横向拉伸约 22%。现按协商分辨率等比缩放、居中、黑底；实测两侧出现对称黑边，任务栏图标不变形。
- 端到端交付验证通过（`protocol/verify_delivery.py`）：托盘发布配对码并创建虚拟屏，Redmi 显示 177 帧，该次会话收到 243 帧、丢帧 0、错误 0，串流中截图 3.48 MB，停止后 15 KB。
- 回归测试通过。`scripts/run-cpp-tests.ps1` 一次运行全部 6 个 C++ 套件，全部 PASS：wire、pairing、sessiontiming、format、avc、bgra。本轮新增的凭证持久化、TLS 分段消息处理与锁屏检测未引入回归。
- RNDIS 只读基线已采集（Redmi K20 Pro，Android 11，`msmnile`，UDC 状态 `configured`）：configfs `g1/functions` 提供 `rndis.rndis` 与 `ncm.0`；活动配置 `b.1` 只链接 `mtp.gs0` 与 `ffs.adb`，无网络功能；手机只有 `wlan0`，无 `usb0`/`rndis0`；Windows 侧 RNDIS 驱动 `usb8023.sys`、`rndismp6.sys` 存在但没有 USB 网络适配器。启用需改写配置并重新绑定 UDC，会导致 ADB 断开，属设备状态变更，尚未执行。
- 2 小时场景测试未执行，不计入通过项（用户取消）。规格要求的场景内容与 USB P95 ≤50 ms、Wi‑Fi P95 ≤90 ms 门槛因此无实测数据。为该项补充的 `server/probes/display_scenario.exe` 已实现并以 `/W4 /WX` 编译通过，尚未在场景测试中使用。
- 托盘补充证书指纹入口：此前 `Fingerprint` 属性存在但菜单没有对应项，手机首次连接必需的 64 位指纹无法从界面获取，属真实可用性缺口。现新增「Copy certificate fingerprint」项，复制到剪贴板并显示前 16 位。
- 托盘地址列表补充 `127.0.0.1`：原先只返回非回环地址，「Switch address」无法切到 USB 通道所需的回环地址。修改后自检输出 `Addresses: 192.0.2.11, 127.0.0.1`，托盘自检再次 PASS。
- 一键启动已实现并实机验证通过。`tray/app.manifest` 声明 `requireAdministrator`，双击即触发 UAC；`build/tray/一键启动.cmd` 与托盘同目录分发。托盘以无参数启动时自动执行启动流程，无需再点菜单。实测：脚本打印 `Started, process id 12260` 后，托盘、`ExtDisplayPhase0Device`、`extdisplay-server` 均在运行，监听 `192.0.2.11:27183`，创建 `\\.\DISPLAY122 primary=0 rect=2560,0,4480,1080`（主屏右侧 1920×1080），无崩溃；结束后进程退出、虚拟屏消失、屏幕恢复单屏。
- 一键启动暴露并修复五处缺陷：① `一键启动.cmd` 原为 UTF-8 无 BOM，中文注释在 GBK 代码页的 cmd 下被拆散成非法命令，脚本立即失败且窗口闪退，现改为纯 ASCII 注释；② 脚本用 `start` 启动后立刻退出，UAC 提示还在等待时窗口已关闭，改用 PowerShell `Start-Process -Verb RunAs` 并回报进程号或错误；③ `StartAndShowConnection` 原先要求虚拟屏已存在才启动，而虚拟屏正由该动作创建，导致自动启动直接返回；④ `OnServiceChanged` 在控件句柄创建前调用 `BeginInvoke` 抛 `InvalidOperationException`，中断了 `StreamService.Start`；⑤ 托盘把带错误详情的状态直接写入 `NotifyIcon.Text`，超过 63 字符抛 `ArgumentOutOfRangeException` 使托盘崩溃，现截断到 63 字符并把服务错误信息限制在 80 字符内。
- `TraySettings` 记住的 DISPLAY 编号在设备重建后失效（实测 121 → 122），现改为名称未知时回退到实际出现的输出并写回配置。
- 托盘界面与文档已中文化：菜单（启动串流、停止串流、切换地址、切换虚拟屏、复制证书指纹、开机自启、退出）、状态文本、连接信息窗口（`tray/ConnectForm.cs`，含复制地址/指纹/配对码按钮）以及 `docs/usage.md`。
- 延迟与丢帧根因已定位并修复。实测发现服务端发送速率失控：手机 17.3 秒收到 767 帧（约 44 fps），而解码器只能消化约 30 fps，导致 242 帧被丢弃（31%），积压同时表现为延迟。原因是移除按帧率节拍的等待后，采集与编码循环按硬件最快速度运行。修复为提交前按 `1'000'000 / fps` 微秒节拍对齐，且截止时间基于当前时刻重算而非固定起点，避免慢帧后产生追帧队列。修复后实测 19.3 秒收到 401 帧、显示 400 帧、丢帧 0。
- 期间发现并撤销一处错误尝试：曾用「桌面静止则跳过编码发送」降低负载，但跳过帧会使异步 MFT 的时间戳不再连续，触发 `Encoded output did not preserve input order` 并断开连接。同时把编码器输出序号改为直接取提交序号而非从样本时间反算（100 ns 单位往返取整会丢失精度）。该跳过逻辑已移除，改为稳定节拍。
- 配对码、自动发现、USB/局域网双模式见下条。
- 手机端启动行为按需求调整：冷启动总是清空上次地址并回到设置界面，重新自动发现后再跳转，不跨启动保留连接信息。只有电脑经 USB 主动推送（intent 带 `host`）时才直接进显示。实测无服务时冷启动停在 `SetupActivity`；有服务时自动发现并跳转到 `DisplayActivity`，40 秒接收 861 帧、显示 860 帧、丢帧 0。界面已移除失效的配对码输入框。
- 自动发现失效已修复。去掉证书后服务端传给发现服务的是空指纹，而客户端仍要求回应中带 32 字节指纹，导致每次回应都被判为格式错误、发现始终失败，用户只能手动输入 IP。现把指纹字段从协议两端移除：服务端回应 `EXTDISPLAY-HERE-2 <地址> <端口>`，客户端只需地址与端口即可解析，标记同时升级为 `-2` 避免与旧格式混用。实测探测收到 `EXTDISPLAY-HERE-2 192.0.2.11 27183`。
- 发现成功后自动进入显示界面，不再需要额外点一次「连接并显示」。实测冷启动自动发现并连接，持续运行 38 秒接收 818 帧、显示 817 帧、丢帧 0；再次冷启动同样直接出画面，9.2 秒 198 帧，无需任何输入。
- 手机端存储现只有 `host`、`port`、`credential` 三项，证书指纹与配对码字段已彻底移除。
- 已移除证书固定与配对码，改为局域网明文直连。原实现要求用户复制 64 位证书指纹、输入配对码，且证书每次重建都会让手机失联；这在操作者自有局域网内没有实际收益。服务端新增 `transport/plain_connection.{h,cpp}` 与 `transport/plain_message_reader.{h,cpp}`，用与 TLS 版相同的接口承载协议，消息封帧、分片缓存与时序逻辑不变；`serveClient` 接受任意客户端，凭证为固定常量。手机端 `ClientService.connectOnce` 改用普通 socket，`SetupActivity` 只保留地址与连接按钮，指纹与配对码字段已删除。实测接收 375 帧、显示 374 帧、丢帧 0，全程无证书、无配对码。
- USB 与局域网均走同一明文链路，USB 仍由托盘通过 `adb` 建立端口转发并推送地址。
- 过程中发现并修复一处构建同步缺陷：托盘目录中的 `extdisplay-server.exe` 未随之更新，导致托盘启动的仍是旧 TLS 服务，请求被以 `Expected a TLS ClientHello` 拒绝。`build-tray.ps1` 会复制最新二进制，改动服务后必须重新执行该脚本，并核对两者 SHA-256 一致。
- 服务端不再输出配对码，托盘改为在收到 `Listening on` 时置 `pairing=ready` 作为就绪标志，自检据此判断启动成功。
- 重启后连不上已定位并修复三处问题。① 未配置开机自启，托盘不会在登录后运行：`schtasks /query` 查无此任务、注册表 Run 键为空，因此重启后没有服务在监听；启动 `一键启动.cmd` 或在托盘菜单勾选「开机自启」即可注册计划任务。② `EnsureReverse` 原先用 `adb reverse --no-rebind`，重启或重插数据线后手机仍持有旧映射，命令报 `cannot rebind existing socket` 失败；改为先 `reverse --remove` 再重建，并用 `reverse --list` 核实映射确实存在。③ 自检路径完全没有调用 USB 配置逻辑，导致该功能在测试中从未被覆盖，现已在 `SelfTest.RunHoldCore` 中补齐，与托盘真实路径一致。
- USB 全自动配对实测通过：托盘输出 `USB reverse established for DEVICE_SERIAL`、`USB configuration pushed to the phone`，服务端状态进入 `已配对，正在串流`，手机 41.9 秒接收 902 帧、显示 901 帧、丢帧 0，并自动保存凭证。USB 模式下用户只需插线并在一键启动选 1，无需手动输入任何信息。
- USB 模式自动配置已实现。`adb reverse` 只能转发单个 TCP 端口，无法承载发现用的 UDP 广播，因此 USB 下手机无法自行找到电脑。新增 `tray/UsbProvisioning.cs`：托盘在 USB 模式下检测已授权设备、自动建立 `adb reverse`，并通过 intent 把地址、端口、证书指纹和配对码推送到手机。`SelfTest.BindAddress()` 让自检按保存的模式绑定地址，USB 绑 `127.0.0.1`、局域网绑实际网卡。
- 手机端「每次打开都停在配对码界面」的真实原因已定位：判断条件把 `pairingCode` 也当作已完成配对，而 `pairingCode` 只是待提交的输入值，从不代表配对成功；同时 USB 模式下 `startDiscovery()` 会用广播结果覆盖已传入的回环地址。现改为只认已保存的 `credential`，且 USB 模式跳过发现。实测冷启动无参数直接进入 `DisplayActivity`，43 秒接收 922 帧、显示 921 帧、丢帧 0。
- 修复一处自己引入的回归：指纹变化保护原先在没有任何凭证时也会清除配对码，导致刚传入的配对码被丢弃、USB 无法完成首次配对。改为仅在已存在凭证时才因证书变化而清除。
- 证书稳定性说明：`server.pfx` 与 `server.pwd` 必须保留。删除 `build/tray/state` 会使证书重新生成、指纹改变，手机保存的凭证随即失效并回到配对界面。这是此前反复「配对后又要求配对」的直接原因，测试中不再删除该目录。
- 连接方式选择前移到一键启动。`一键启动.cmd` 启动时先询问 `1. USB` 或 `2. 局域网`（默认局域网），并以 `--mode usb` / `--mode lan` 传给托盘；托盘据此写入 `tray.ini`（USB 写 `address=127.0.0.1`、`mode=usb`，局域网写实际网卡地址）。实测选 1 后输出 `Starting in USB mode` 并提示执行 `adb reverse`，配置写入 `address=127.0.0.1`、`mode=usb`，虚拟屏正常创建。托盘菜单内的「连接方式：USB / 局域网」仍保留，运行中也可切换。
- 手机端不再反复要求输入配对码。原判断把 `pairingCode` 也算作已完成配对，而 `pairingCode` 从不代表配对成功，导致每次启动都停在输入界面。现改为只认已保存的 `credential`：只要存在凭证就直接进入显示界面，只有显式 `resetPairing` 或证书指纹变化时才丢弃凭证。
- 局域网自动发现已实现并验证通过。服务端新增 `server/src/transport/discovery.cpp`，在串流端口 +1（默认 27184）上监听 UDP 探测，收到固定标记 `EXTDISPLAY-DISCOVER-1` 后回应 `EXTDISPLAY-HERE-1 <地址> <端口> <证书指纹>`，仅回传本就需要给手机的公开值。手机端新增 `Discovery.kt`，广播探测并解析回应。实测服务端输出 `Discovery on 192.0.2.11:27184`，`Get-NetUDPEndpoint` 确认该端口监听，手机侧 `nc -u` 收到完整回应含 64 位指纹。手机 App 界面改为自动填入地址与指纹，用户只需输入 6 位配对码，地址与指纹字段收进「手动设置」区，供 USB 链路或被热点隔离时使用。
- 配对码由 32 位十六进制缩短为 6 位数字，并改为跨重启稳定。两端用同一确定性展开把 6 位数字还原成 16 字节凭证（服务端 `credentialFromDigits`、客户端 `PairingCode.credential`），线协议与凭证强度不变。实测服务端输出 `Pairing code: 863853`，重启后仍为 `863853`。此前每次重启都生成新码，未完成配对的手机会永久失联。
- 延迟优化四项：服务端 accept 后设 `TCP_NODELAY`；客户端 `PinnedTls` 在底层 socket 与 TLS socket 均设 `tcpNoDelay`；服务端发送循环去掉按帧率节拍的 `sleep_until` 等待，改为编码完成即发；手机端解码输入等待由 5 ms 降为 1 ms。这些是代码级修复，尚缺修改前后实测对比。
- 使用说明、连接信息窗口与托盘提示已同步为 6 位配对码。
- 使用说明见 `docs/usage.md`。
- 注销与切换会话、后台拉起、开机无人值守行为未单独验证。

## 交付摘要 · 2026-12-06

按规格 v1.1 完成 Phase 0–2 的功能实现与实机验证，Phase 3 未开展。

**已实测通过**

- Phase 0：IddCx 虚拟显示驱动安装并启动，独立输出位于主屏右侧 1920×1080，卸载可逆。
- 采集与编码：DXGI 抓取虚拟屏，CPU BGRA→NV12（ASan 校验），Intel Quick Sync 硬件编码，1080p30 与 720p 输出经独立 SPS 解析确认。
- 传输与协议：固定头、长度与负载校验、分片与粘包、TLS 1.2 叶证书 SHA-256 固定、一次性配对码与凭证持久化。7 条正常向量与 13 条非法向量两端逐字节一致。
- 端到端：USB（`adb reverse`）与第三设备热点两条链路均完成配对与硬解显示，稳定 30 fps、丢帧 0、错误 0。
- 可靠性：服务中断 8 秒后自动恢复；断流清屏；锁屏停止发送；画面保持 16:9。
- Windows 侧：托盘启停、状态与配对码、地址与虚拟屏切换、提权登录自启。

**未覆盖**

- 2 小时场景性能长跑（用户取消），USB P95 ≤50 ms 与 Wi‑Fi P95 ≤90 ms 无实测数据。已有延迟证据仅为 USB 通道 30 秒流的帧间隔抖动 p50 −0.11 ms、p95 9.29 ms。
- RNDIS 启用与回退（需设备变更批准），仅完成只读基线。
- 相机法屏幕到屏幕绝对延迟。
- 60 fps 显示：本机解码器输入缓冲固定 4 个，1080p60 实测约 32 fps，已按要求固定 1080p30。
- 注销与切换会话、后台拉起、开机无人值守。

## 60 fps 和低延迟复测 · 2026-12-18

- 手机为 Redmi K20 Pro，Android 11，使用 `OMX.qcom.video.decoder.avc`。同一条 USB 链路每档回放约 12 秒。1080p30 的实际呈现为 29.81 fps。720p60 和 1080p60 均达到 59.64 fps（SurfaceFlinger 各 126 个有效呈现时间戳）。两种 60 fps 档均收到 720 帧、提交 720 帧、提交丢帧 0。
- Android 收帧到将解码帧交给 Surface 的平均耗时约为 1080p30 的 10.9 ms、720p60 的 8.2 ms、1080p60 的 11.4 ms，取约 10 秒的运行日志。屏到屏 P50、P95 仍待按规格使用高速录像测量。
- Android 解码采用独立输出回调。60 fps 档使用专用 OpenGL 渲染线程。在同一设备上，普通视频 Surface 路径实测约 30 fps，应用界面合成路径实测约 45–53 fps。连接换档时重新创建 Surface，三档之间断开和重连成功。
- Windows 可执行文件和 Android APK 构建通过。6 套 C++ 回归及 Intel Quick Sync 的 90 帧硬编码探针通过。
- 真实 Windows 1080p60 扩展屏经 DXGI、Intel Quick Sync 和 USB 串流到同一部 K20。虚拟屏上运行滚动文字、窗口移动和色块场景。服务器发送 720 帧，手机收齐并提交全部 720 帧，提交丢帧为 0。Windows 两个 5 秒窗口的发送速率约为 58.4 和 56.4 fps，SurfaceFlinger 采样的实际呈现为 55.31 fps（126 个有效时间戳）。
- Windows 在原尺寸采集时直接把 BGRA 转成 NV12。上述真实副屏测试中，采集平均约 7.0–7.4 ms，硬编码平均约 7.4–7.9 ms，写入 TCP 平均约 0.1 ms。手机收帧到交给 Surface 平均约 9.9–10.8 ms。
- 单独试过 DXGI 非阻塞读回。该机上编码输出等待反而上升，实际呈现约 20.9 fps。交付版本采用真实副屏测得 55.31 fps 的采集路径。
