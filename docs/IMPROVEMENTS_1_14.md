# 1.14.0 改进清单

[文档中心](INDEX.md) · [GitHub 更新步骤](GITHUB_UPLOAD.md)

| 改进 | 已完成内容 | 查看位置 |
| --- | --- | --- |
| 代码可读性 | 统一四空格缩进，展开条件与循环，补业务边界注释；排版时核对代码标记 | src、.clang-format、scripts/format_sources.py |
| 环境配置 | 共享工具发现、可覆盖的本地路径配置、只读依赖检查 | scripts/check-environment.ps1、tools.example.json |
| 项目展示 | 重写 README，突出推荐、预约助手与采购辅助，补虚构样例截图 | README.md、screenshots |
| 文档组织 | 当前运行指南、开发说明、历史记录分层，补完整依赖和排错 | INDEX.md、GETTING_STARTED.md、archive |
| 自动检查 | 仓库检查、Windows 四个工程编译、手动可选 MySQL 回归 | .github/workflows、CI.md |
| 版本交付 | 动态读取版本号、完整运行包、GBK 源码快照、标准 SHA256、发布说明 | scripts/prepare-release.ps1、RELEASING.md |
| 首页重点 | 开头突出三个特色，细节按文档入口展开 | README.md |
| 中文阅读 | 提供 UTF-8 离线阅读页与原文件 SHA256，正式源码仍为 GBK 无 BOM | code-browser/index.html、SOURCE_ENCODING.md |
| 权利说明 | 按作者选择保留全部权利，补第三方说明，随包保留 Qt 许可文本 | 根目录 LICENSE、THIRD_PARTY_NOTICES.md |

本地后台 240 项通过；页面专项 130 项在本轮先前许可期间完成。收到停止页面测试的要求后未再执行页面测试。云端工作流尚待推送后运行，不将本地通过等同于云端通过；跨电脑完整验收尚未完成。

本轮没有自动提交、推送或创建在线 Release。原业务数据库未用于初始化或测试。
