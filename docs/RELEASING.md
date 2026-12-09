# 发布版本到 GitHub

[文档中心](INDEX.md) · [上传步骤](GITHUB_UPLOAD.md)

## 本地准备

版本号以 LibrarySystem.pro 为准，当前 v1.14.0。先完成后台验证；页面测试仅在当次允许时执行。之后运行：

```powershell
.\scripts\prepare-release.ps1
```

脚本先构建、部署 Qt 依赖并执行无窗口 --self-check，然后整理到 dist/release/v1.14.0：

- LibrarySystem-1.14.0-Windows-x64.zip：完整运行包。
- 同名 .sha256.txt：运行包校验值。
- LibrarySystem-1.14.0-Source-GBK.zip 及其 .sha256.txt：当前工作目录的源码快照，保留 GBK 字节，不包含 .git、构建目录和私人配置。
- RELEASE_NOTES.md：可直接粘贴的发布说明。
- release-manifest.json：准备时的基础提交、工作目录修改状态和资产名称，供核对。

脚本不会创建 Git 提交、标签或在线 Release。源码快照包括未提交的当前修改，因此必须先将同一批内容提交、推送，再选择对应提交发布。

## 在线发布

1. 按[上传步骤](GITHUB_UPLOAD.md)将本轮全部修改推送，检查 Actions。编译或测试失败时先处理，不把旧成功状态当作当前通过。
2. GitHub 仓库 → Releases → Draft a new release。
3. 新建标签 v1.14.0，目标选择刚推送的提交；标题填写 `v1.14.0 项目展示与开发体验完善`。
4. 将 RELEASE_NOTES.md 正文复制到说明。
5. 添加运行包、源码快照和两份校验文件；可同时添加 release-manifest.json。不要上传私人备份或连接配置。
6. 核对第三方许可文本、测试范围与附件，再点击 Publish release。

建议先在另一台干净 Windows 环境验证解压、ODBC 配置和登录。当前本机自检不代表跨电脑完整验收。私人仓库附件仍需有权限的 GitHub 账号查看。

运行包保留动态链接 Qt DLL 与随包许可文本，具体依赖见[第三方说明](../THIRD_PARTY_NOTICES.md)。原创部分保留全部权利，不把此版本称为 MIT 开源发布。
