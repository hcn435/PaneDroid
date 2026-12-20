# 传输协议 v1

此文件定义 ExtDisplay v1 的线格式。C++ 与 Kotlin 通过共用字节向量检查兼容性。每条消息为 **16 字节固定头 + 负载**，整数无符号、小端序。TCP 读写允许分片与粘包，必须读足声明长度。先校验头和消息级上限，再分配负载。发现未知版本、消息、保留位、非法状态、截断或超限时关闭该连接并记录原因。

| 偏移 | 字节 | 字段 | 定义 |
| ---: | ---: | --- | --- |
| 0 | 2 | magic | 固定字节 `ED DA` |
| 2 | 1 | type | 见下表 |
| 3 | 1 | flags | 仅 `VIDEO_FRAME` 的 bit 0 表示 IDR，其他位置零 |
| 4 | 4 | payload_len | 负载字节数，不含头部 |
| 8 | 8 | timestamp_us | 仅视频使用，Windows 采集端单调时钟微秒，与帧一同传递，其他消息填零 |

定义 `u8/u16/u32` 为对应宽度整数。所有结构按列出顺序紧密排列，无填充。`SPS`/`PPS` 各为一个原始 H.264 NAL（含 NAL header，无 start code），单项 1–1024 字节。`VIDEO_FRAME` 内各 NAL 统一使用 4 字节 Annex B 起始码 `00 00 00 01`。

| type | 名称 | 方向 | 负载及上限 |
| --- | --- | --- | --- |
| `01` | HELLO | 手机 → PC | `u16 version=1, u8 auth_kind, credential[16], u8 max_level, u8 mode_count, mode[mode_count]`。`auth_kind=1` 一次性配对码，`=2` 已配对凭证。`max_level` 为十进制 41 或 42。`mode` 为 `u16 width, u16 height, u16 fps`，共 1–8 项，宽高为正偶数，宽不超过 1920、高不超过 1080，fps 为 30 或 60。最大 69 字节。 |
| `02` | HELLO_ACK | PC → 手机 | `u16 version=1, saved_credential[16], Format`。使用配对码认证时返回暂存凭证，使用凭证认证时该字段为 16 个零。最大 2084 字节。 |
| `10` | VIDEO_FRAME | PC → 手机 | `u32 format_id`，随后 1 个完整 H.264 access unit，AU 至少 5 字节、至多 4 MiB。每个 IDR AU 将本代 SPS/PPS 放在首个 VCL NAL 之前。 |
| `20` | HEARTBEAT | 双向 | 空负载。 |
| `21` | REQUEST_KEYFRAME | 手机 → PC | `u32 format_id`。同一连接最多每秒处理一次。 |
| `22` | SET_FORMAT | PC → 手机 | `Format`，最大 2066 字节。 |
| `23` | FORMAT_READY | 手机 → PC | `u32 format_id`，仅在当前格式解码器配置完成后发送。 |

`Format` 的布局为 `u32 format_id, u16 width, u16 height, u16 fps, u32 bitrate_bps, u16 sps_len, u16 pps_len, SPS[sps_len], PPS[pps_len]`。宽、高和 fps 表示码流格式，宽高为有效显示尺寸。首代 `format_id=1`，每次切换递增，重连重置。`bitrate_bps` 表示建立本代格式的目标码率，其后只调码率可原地完成。任何会改变码流配置的尺寸、标称 fps、SPS 或 PPS 变化必须发布新代。编码器可在同一标称 fps 下减少静态画面的送帧频率。

## 状态与顺序

1. TLS 建立后手机在 5 秒内发 HELLO。PC 认证后，从手机明确列出的模式与编码器实际支持的交集中选取当前虚拟屏可等比缩放得到的模式，默认优先 1080p30，其次 720p30，60 fps 须显式开启并通过双方验证。以实际编码产生的 SPS/PPS 验证 profile/level，再发 HELLO_ACK。无交集时关闭连接并记录原因。
2. Android 把带 Annex B 起始码的 SPS/PPS 分别设置为 `csd-0`、`csd-1`，启动解码器后发 `FORMAT_READY`。PC 收到当前代确认后发该代首个 IDR，之后才发送依赖帧。HELLO_ACK 或 SET_FORMAT 发出 5 秒内未收到确认则断开。
3. 切换分辨率时，若用户要求调整 Windows 虚拟屏模式，由托盘调用系统显示配置 API 并确认 mode commit。仅为网络降级而调视频分辨率时，保留虚拟屏桌面模式。PC 以单一写入者完成旧消息，停止旧代视频，丢弃未写入的旧帧，再发 SET_FORMAT。Android 丢弃旧代解码缓冲并重建 MediaCodec，确认后才接收新代 IDR 及后续帧。传输接收端在新格式就绪后仍以 IDR 为恢复点。
4. 握手后双方每 2 秒发心跳，静态画面期间继续发送。按各自单调时钟，6 秒未收到该连接的任何合法消息即关闭。无新画面时保持连接，Windows 暂停采集时关闭流以触发手机清屏。Android 按 1、2、5、10 秒退避，之后最多每 10 秒一次，自断线起最多重试 5 分钟。成功收到 IDR 后重置退避。每次新连接需重新握手。

握手后，心跳允许在等待 `FORMAT_READY` 期间发送，但不会延长格式确认的 5 秒期限。手机只为已确认的当前格式发送 `REQUEST_KEYFRAME`。PC 收到上一代滞留的请求时忽略，不触发关键帧或断开，因为它可能与 `SET_FORMAT` 在两个 TCP 方向上同时传输。当前代未确认时的请求以及指定未来代的请求属于协议错误。Android 在恢复时继续读取并丢弃当前代的非 IDR 帧，直到收到新的 IDR。证书校验固定 TLS 对端叶证书 DER 编码的 SHA-256 摘要，并检查证书有效期。IP 和 mDNS 名称只用作寻址。

任意方向的空心跳完整报文为 `ED DA 20 00 00 00 00 00 00 00 00 00 00 00 00 00`。共享 `wire-fixtures.tsv` 已覆盖每种消息、分片、粘包、超限、错误字节序和缺少 SPS/PPS。无效凭证、新代确认前收到视频、丢失 IDR 和心跳超时由会话层测试覆盖。

## TLS 与身份验证

两条链路均用 TLS 1.2 或以上，复用同一自定义协议。PC 首次生成本地服务器证书，在托盘或开发版 CLI 显示完整 SHA-256 证书指纹及一次性 128-bit 随机配对码。Android 经用户核对指纹或扫描本机二维码后，在 TLS 握手中固定该证书指纹，匹配后才发 HELLO。配对码 5 分钟有效，重复失败限速。PC 在 HELLO_ACK 前暂存独立的 128-bit 配对凭证，同一配对码重试时返回同一暂存凭证。Android 在首次发送 FORMAT_READY 前持久化凭证。PC 收到该确认后提交配对并作废配对码。若确认前断开，手机可在原有效期内凭暂存凭证重连，过期则重新配对。两端用受限存储保存凭证。界面支持解除配对。证书或指纹改变时重新配对，日志隐藏凭证。单活连接由 PC 管理，旧连接退出后由已配对手机重连。
