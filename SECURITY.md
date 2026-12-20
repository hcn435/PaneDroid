# Security policy · 安全问题反馈

PaneDroid is a developer preview. Reproduce issues on the latest source if safe. Older previews have no guaranteed backports.

## Reporting privately

Use the repository Security tab and choose **Report a vulnerability** if available. Include the affected version or commit, prerequisites, observed impact, minimal reproduction using synthetic content and any suggested fix. Never send private keys, passwords or unredacted screen recordings.

If private reporting is unavailable, open a public issue requesting a private contact channel **without technical details**. Wait for the maintainer to establish that channel before sharing sensitive information. Do not post a public proof of concept.

## Known limitations

LAN mode currently transmits unencrypted video without viewer authentication. Any reachable device may be able to view the extended screen. Use USB by default. Only enable Wi-Fi on an isolated network you trust. Stop the stream from the tray when done. Closing the connection dialog alone does not stop it.

Authorize USB debugging only on a PC you trust. Adding the optional driver requires administrator approval. Never disable Windows signature enforcement or install a local signing certificate to run a downloaded build.

## 中文报告指引

如仓库已开启私密漏洞报告，请从 Security 标签下的 Report a vulnerability 入口提交。说明版本、必要条件、影响和使用模拟数据的最小复现过程。如入口尚未启用，请先在公开 Issue 中仅请求私密联系方式，不要公开漏洞细节、真实画面、密钥或设备信息。

优先使用 USB。当前 Wi-Fi 不加密也不验证观看设备，仅限可信隔离网络。遇到非预期连接，请立即在托盘停止串流。发布者身份、上游驱动签名及软件包边界见[签名政策](docs/code-signing.md)。
