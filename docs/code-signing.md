# Code signing policy

PaneDroid 0.1.4 is a developer preview. The Windows preview installer is unsigned. The project has not been approved for public code signing. There is no published certificate for PaneDroid on Windows.

## Windows

- The project builds five executables from this repository. A local developer can sign copies and the resulting MSI using a self-signed test certificate. These builds are for local checks only. Do not distribute them or add the certificate to a trust store.
- The original Virtual Display Driver 26.12.3 files retain their upstream catalog and license. That catalog applies only to the upstream driver files. See [third-party notices](../THIRD_PARTY_NOTICES.md).
- The preview build extracts the MSI, compares the nine payload files with the inputs, and runs the 104 checks in the pinned WiX 3.14.1 darice.cub. A failed check or incomplete run stops the build. ICE91 warnings are documented in [the verification notes](preview-0.1.4.md).
- A future public signing workflow must build from a reviewed commit, sign the five project executables, package and sign the MSI, verify publisher trust and timestamp, and repeat payload and ICE checks. The upstream driver must remain intact. A local test signature is never eligible for public release.

## Android

The application ID is **io.github.hcn435.panedroid**. The maintainer signs direct APK releases with the same offline-capable RSA key. The SHA-256 fingerprint of the public signing certificate is recorded in [release-cert.sha256](../android/release-cert.sha256). Use Android SDK apksigner to verify the APK and compare its certificate fingerprint. Developer builds use **io.github.hcn435.panedroid.dev**. The old test application uses **local.extdisplay**. Its data and update history are separate.

## Responsibility and review

The proposed initial committer, reviewer for external contributions and release approver is [hcn435](https://github.com/hcn435). Contributors must have their changes reviewed by a maintainer before release. Signing requests must be tied to reviewed source and explicitly approved by a maintainer. All maintainers must enable multi-factor authentication for repository and signing accounts before the public signing service is used.

## Privacy and system changes

PaneDroid streams the extended Windows display to an Android client over USB or a network. Both applications start with USB by default. Wi-Fi requires a new risk confirmation. The Android app performs LAN discovery only after consent. A missing ADB installation is handled with manual setup instructions. In this preview, LAN video is unencrypted and the Windows host does not authenticate viewers. Any reachable device may be able to view the display. Only use an isolated, trusted network. Stop streaming from the Windows tray when finished.

Installation creates per-user files, shortcuts and settings. Adding the bundled driver is a separate administrator-approved action. USB use requires Android debugging authorization. Uninstalling the app leaves settings and system drivers in place. See the [setup and removal guide](usage.md).
