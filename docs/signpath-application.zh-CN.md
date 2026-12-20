# PaneDroid 免费开源签名申请准备

截至 0.1.4，申请尚未提交，项目没有获得 SignPath 的公开签名资格。申请入口见 [SignPath Foundation](https://signpath.org/apply)，提交前逐项复核[官方条件](https://signpath.org/terms)。

## 可用的英文项目介绍

PaneDroid turns an Android phone or tablet into an extended display for Windows 11. The Windows host creates a virtual display, captures frames and streams H.264 video to an Android receiver over USB or a local network. The preview is intended for developers. LAN streaming is unencrypted and unauthenticated. The installer includes the upstream Virtual Display Driver 26.12.3 files with their original catalog and license. Adding the driver requires a separate confirmation and administrator approval.

## 申请资料

| 项目 | 填写内容或待确认项 |
| --- | --- |
| Project | PaneDroid |
| Maintainer | hcn435，联系邮箱由维护者在申请页直接填写 |
| License | MIT，见根目录 LICENSE 和 THIRD_PARTY_NOTICES.md |
| Source repository | 拟用 https://github.com/hcn435/PaneDroid，公开后确认实际地址 |
| Windows release | 提供同一公开源码版本的 x64 MSI 下载页及其 SHA-256，当前只有本地构建 |
| Requested signing scope | PaneDroid.exe, ExtDisplayTray.exe, ExtDisplayPhase0Device.exe, extdisplay-server.exe, capture_wgc.exe and the final MSI |
| Exclusions | No re-signing of upstream VDD files. Android uses its own signing key. |
| Security | 提交前确认维护者角色和双重验证，并披露局域网风险与驱动行为 |

## 提交前

1. 先按源码优先的计划公开经检查的仓库。确认许可证、第三方许可、用户隐私说明、局域网警告和卸载说明齐全。源码包不含本地签名材料、日志、构建缓存或测试证书。
2. 再经维护者确认发布与申请格式一致的 Windows MSI 开发者预览。只有公开源码或本地 ZIP 尚不足以满足已有对应形式发行版的条件。不要上传 local-test 版本。
3. 在首页和下载页加入 [Code signing policy](code-signing.md)。核对参与人员、审批流程、双重验证和项目维护记录。服务生效后按官方条款补充指定署名并明确适用版本。
4. 在公开仓库用固定源码提交生成可追溯的 Windows 构建。申请仅覆盖本项目编译的文件。待服务开通后再依据其项目配置接入审批、签名、时间戳和证书链校验。
5. 将公开仓库、实际下载页、构建记录和签名政策链接填入申请页。不可上传安卓私钥、密码、本地测试证书私钥或个人凭据。

## 本地验收与公开签名之间的差别

本地测试包验证了文件内容与指定测试证书的对应关系。Windows 的默认信任链检查仍会失败。禁止把测试证书导入用户的受信任根，禁止把第三方驱动的签名用作主程序的发布者证明。
