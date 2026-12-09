# 代码修改与贡献说明

项目目前用于个人作品展示，原创内容保留全部权利，见[LICENSE](LICENSE)。本文件说明修改约定，不额外授予复用许可。

## 开始修改

先阅读[快速开始](docs/GETTING_STARTED.md)、[架构](docs/ARCHITECTURE.md)和[源码入口](docs/CODE_GUIDE.md)。使用独立演示数据库，不使用真实读者数据。

- C/C++ 使用真实 GBK（Windows-936）、无 BOM；其他文本按项目约定 UTF-8。
- 只编辑 main.cpp、src 和 tests 原文件，不编辑 build 下的临时 UTF-8 副本。
- 使用 .clang-format 统一四空格缩进。每个条件和操作独立成行；长 SQL 和字面量可保留长行，避免为了换行改变内容。
- 界面负责交互，业务资格、权限与事务规则放在 service。注释解释限制、原因和事务边界，避免重复代码字面含义。
- 业务写入需考虑审计、失败回滚及身份失效；新增功能同步操作说明。

## 排版与提交检查

```powershell
python scripts/format_sources.py --clang-format '你的clang-format.exe完整路径'
python scripts/check_source_encoding.py
python scripts/build_code_browser.py
python scripts/check_repository.py
.\scriptsuild.ps1
.\scripts	est-backend.ps1
```

排版脚本以 UTF-8 临时输入运行 clang-format，核对代码标记未变后以 GBK 写回；出现不一致会停止该文件。排版检查追加 --check。

页面测试会打开窗口，需要当次使用者许可；未运行的测试应如实记录。修改说明写清触发场景、行为变化和实际验证。提交应围绕单个目的，避免把私人配置、备份、build、dist 或 test-runs 加入 Git。

源码与只读阅读页需一起更新，GitHub Actions 会检查是否同步。上传与发布见[操作步骤](docs/GITHUB_UPLOAD.md)。
