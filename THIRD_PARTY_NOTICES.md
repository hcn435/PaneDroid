# Third-party notices

## Android runtime

Both APK variants include [Kotlin Standard Library 2.2.10](https://central.sonatype.com/artifact/org.jetbrains.kotlin/kotlin-stdlib/2.2.10) and its dependency [JetBrains Annotations 13.0](https://central.sonatype.com/artifact/org.jetbrains/annotations/13.0). Both use the Apache License, Version 2.0. See the files Apache-2.0.txt and NOTICE.txt in `android/app/src/main/assets/licenses/` in source and `assets/licenses/` inside each APK. The Android setup screen also exposes them under 开源许可. For a binary preview ZIP, see Apache-2.0.txt and Android-NOTICE.txt.

## Gradle Wrapper

The Apache-2.0-licensed Gradle 9.4.1 wrapper is included for bootstrapping builds. Its distribution license and attribution files are in `android/gradle/wrapper/`. The Gradle distribution and dependency caches are not included. See [Gradle](https://gradle.org/).

## Windows builds

WiX 3.14.1 links the Windows installer using the WixUI extension and runs the darice validation rules. WiX build tools and the Android platform tools are not included in the source ZIP. ADB must be installed separately by the user.

## Virtual Display Driver 26.12.3

PaneDroid includes MttVDD.inf, MttVDD.cat and MttVDD.dll from the [official x64 driver-only archive](https://github.com/VirtualDrivers/Virtual-Display-Driver/releases/tag/26.12.3). The files are unmodified.

Copyright (c) 2024 Virtual Display. See the [upstream MIT license](https://github.com/VirtualDrivers/Virtual-Display-Driver/blob/26.12.3/LICENSE). The full notice is included as installer/VDD-LICENSE.txt in source, and VDD-LICENSE.txt in the package and installation directory.

Archive SHA-256 `9238068c6288e05445381e7bfb111d71e1a554d44f5f9293d5156d181c83c066`.

驱动目录签名者为 SignPath Foundation。该签名只适用于上游驱动目录覆盖的文件，不涵盖 PaneDroid MSI 或 Android APK。安装器不覆盖第三方全局配置，不安装额外的证书或控制台。卸载拓屏时会保留系统驱动库中的驱动。

The legacy ExtDisplayPhase0 developer build uses [Microsoft Windows Driver Samples](https://github.com/microsoft/Windows-driver-samples/tree/d5569c08aa2818c6240744bb47a00f67f20fdb54/video/IndirectDisplay). Its driver package is excluded from the MSI. The build adaptation copies the upstream license when generating legacy sources.
