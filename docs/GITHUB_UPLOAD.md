# 将本轮修改更新到 GitHub

[文档中心](INDEX.md) · [改进清单](IMPROVEMENTS_1_14.md) · [发布版本](RELEASING.md)

## 更新源码

1. 打开 GitHub Desktop，选择 LibrarySystem。Repository → Show in Explorer，确认是 `D:/GitHubUpload/LibrarySystem`。
2. Changes 中检查本轮全部修改。旧源码删除、新 src 路径新增是之前目录整理的正常结果，应一起提交。包含 README、LICENSE、THIRD_PARTY_NOTICES.md、docs、scripts、tests、.github、.clang-format 和 tools.example.json。
3. build、dist、test-runs、work、tools.local.json、连接配置及私人备份不应进入提交。不要强制添加被忽略的文件。
4. Summary 填写 `完善项目展示、代码排版、环境检测和版本交付`，点击 Commit to main。这一步只保存本地提交。
5. 点击 Fetch origin；若有远程新提交，先 Pull 同步并解决冲突，不使用强制推送。再点击 Push origin。
6. Repository → View on GitHub。浏览器登录有权限的账号后查看最新提交、src 目录、README 截图和 LICENSE。
7. 在 Actions 检查 Repository checks 和 Windows build。首次云端运行尚未验证，若失败查看第一处错误；不能把旧提交的绿勾当作这次通过。

无需重新建立仓库或修改 origin。仓库仍可保持私有，公开展示需另行决定。

## 发布运行包

dist 中的 ZIP 不随源码上传。将 `dist/release/v1.14.0` 中运行包、源码快照及两份校验文件添加到 GitHub Releases；标签选择刚推送的对应提交，正文使用其中 RELEASE_NOTES.md。详细步骤见[发布说明](RELEASING.md)。

## 中文与授权

正式 C/C++ 源码保持 GBK 无 BOM。GitHub 的 HTML 文件页不会运行源码阅读页，需下载后本地浏览器打开 docs/code-browser/index.html。复制后仍需以 GBK 保存并核对字节。

原创内容按作者选择保留全部权利，见 LICENSE；第三方组件按各自许可。公开仓库不代表采用 MIT 许可证。[GitHub 授权说明](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/licensing-a-repository)
