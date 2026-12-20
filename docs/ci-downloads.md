# PaneDroid · Developer test files / 开发测试文件

These files are for local testing. The MSI is unsigned and can upgrade an existing preview. The developer APK uses a temporary debug certificate, so subsequent builds may not update it in place. The unsigned release APK and private signing material are excluded.

Check SHA256SUMS.txt against a trusted copy or a verified GitHub attestation. A matching digest alone cannot authenticate the publisher. Extract the source ZIP in a separate folder before following docs/build.md.

Windows 安装包尚无公开签名，安装可能升级现有版本。安卓开发版使用临时测试签名，不同构建之间可能无法覆盖安装。请使用独立测试环境。默认使用 USB，ADB 需要手动配置。Wi-Fi 画面明文传输且无需配对，仅限可信隔离网络。

The optional driver retains its upstream license and catalog. See THIRD_PARTY_NOTICES.md and the Code signing policy in docs/code-signing.md inside the source archive.
