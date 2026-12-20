# Contributing · 参与贡献

Start with [build instructions](docs/build.md) and [the security policy](SECURITY.md). For a large change, open a feature request describing what the user needs and how to verify it. Keep fixes focused and add a regression test when possible.

## Before opening a pull request

1. Use a topic branch and build from the repository root. Run the commands below in PowerShell 7. Choose an unused output folder.
2. If you add or remove files, update scripts/source-files.txt with reviewed relative paths using forward slashes. Stage the changes before testing. The Git file list and archive list must agree.
3. Describe the user-visible effect and state which devices and connection modes you actually tested. Separate test results from expectations.
4. Remove private screen contents, local addresses, serial numbers, pairing information and personal paths. Never commit credentials or generated apps. Changes to bundled dependencies must include license and source information.

~~~powershell
./scripts/test-connection-policy.ps1
./scripts/run-cpp-tests.ps1
./scripts/ci.ps1 -Output ./dist/review
~~~

The last command includes the first two checks, builds both platforms and verifies the source archive. See [CI details](docs/ci.md). Developer builds need no release credentials. A debug APK built with another key may require a separate test device or profile. Avoid removing an existing application or its data to test a pull request.

## 提交前检查

先读[构建说明](docs/build.md)和[安全政策](SECURITY.md)。建议一次提交一个主题。新增或删除文件时同步修改源码清单，确认 Git 暂存内容里没有本地配置、安装包或密钥。执行上面的检查并说明真实测试环境。没有实测的项目请明确标出。

不要在公共网络上测试明文 Wi-Fi。不要用真实聊天、账号或敏感文件做演示。安装新版 MSI 可能升级已有版本，安装和卸载回归应在可还原的独立环境进行。
