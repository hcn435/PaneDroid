# Build checks and provenance · 构建与来源证明

[Workflow](../.github/workflows/build.yml) · [Code signing policy](code-signing.md) · [Local build prerequisites](build.md)

| 触发方式 | 执行内容 |
| --- | --- |
| Pull request | 只读检查，构建和测试，不上传预览包，不申请证明 |
| 推送到 main | 运行相同检查，保存开发测试文件 14 天 |
| 手动运行 | 保存开发测试文件。仅公开的 hcn435/PaneDroid 主仓库在 main 分支手动运行时，进入独立的来源证明任务 |

GitHub Actions must be enabled for these checks. No job creates a public release or uses production signing keys. Do not use pull_request_target for builds of contributor code. Review changes to the workflow, build scripts, dependency sources and hashes before merging.

## Local run

From the checkout root in PowerShell 7, stage reviewed source files, then choose a fresh directory. The offline switch applies only to Android dependencies after a successful download. Windows may still need network access.

~~~powershell
./scripts/ci.ps1 -Output ./dist/review
./scripts/verify-checksums.ps1 -Directory ./dist/review
~~~

The build checks the source list, document links, C++ tests, connection policy, the unsigned Windows MSI, ICE report, developer APK, unsigned Android release variant and Android Lint. Test downloads include only the source ZIP, unsigned MSI, developer APK, ICE report, checksums, guidance and licenses. Never use CI debug APKs as production updates.

## Checking downloads

Extract the Actions artifact into an empty directory. Use the verifier from a trusted checkout. If the maintainer has completed a manual run with attestations, check the downloaded manifest against the repository before relying on it. Run these from the checkout root, replacing the download directory as needed.

~~~powershell
gh attestation verify ./downloads/SHA256SUMS.txt -R hcn435/PaneDroid --signer-workflow hcn435/PaneDroid/.github/workflows/build.yml
./scripts/verify-checksums.ps1 -Directory ./downloads
~~~

校验清单可发现文件变动。来源证明关联 GitHub 工作流和构建输入，不能替代 Windows 发布者签名或 Android 正式签名。请核对证明中的提交与目标版本。普通推送没有请求证明，首次手动运行及权限仍需上线后验证。

## Maintainer checklist

- Before publishing, review tracked files, MIT and third-party notices, and enable private vulnerability reporting where available.
- After publication, confirm main is the default branch. Review the first build logs, then run **Build and verify** manually on main. Verify the downloaded manifest and compare its source commit.
- Only publish binaries after separate review of installer behavior, phone compatibility and signing. Keep all local test certificates and production keys out of Actions.
