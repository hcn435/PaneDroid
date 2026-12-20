# Changelog · 更新记录

## 0.1.4 · Source preview / 源码预览

- Build the Android client with the Gradle wrapper. The developer app has its own ID, io.github.hcn435.panedroid.dev. The release ID is unchanged.
- Start in USB mode, show manual ADB setup guidance when needed and ask for confirmation before using Wi-Fi. LAN video is still unencrypted and unauthenticated.
- Include third-party notices in both APK variants. Redact local identifiers in historical test notes and package sources from an explicit list.
- Add local and GitHub checks for both platforms, developer download checksums and a manual provenance workflow. No public release has been created by these checks.

安卓开发版支持独立安装。电脑和手机默认选 USB，缺少 ADB 时只显示手动配置教程。局域网使用前要求确认风险，仍然明文传输且无需配对。新增 APK 内置许可、源码归档校验、自动构建与来源证明流程。

[本地验证范围](docs/preview-0.1.4.md) · [Code signing policy](docs/code-signing.md)

## 0.1.3 · Signing and packaging

Separate Android release identity, APK signature checks, Windows local signing tests and ICE package validation. [验证记录](docs/preview-0.1.3.md)

## 0.1.2 · Virtual display

Optional Virtual Display Driver support alongside the legacy driver. [硬件测试](docs/preview-0.1.2.md)

## 0.1.1 · Preview installer

Per-user installation and upgrade testing. [测试记录](docs/preview-0.1.1.md)
