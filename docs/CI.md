# 自动构建与验证

[文档中心](INDEX.md)

## 每次推送或 Pull Request

- Repository checks：Ubuntu 上检查 GBK 源码、UTF-8 元数据、文档链接与源码阅读页是否同步。
- Windows build：Windows 2022、Qt 6.8.3 / MinGW 13.1，编译主程序和三个测试工程，不打开页面。
- 编译产物以 Actions artifact 保留 7 天，裸 exe 仅用于编译取证，不是完整可运行发布包。

## 手动后台数据库测试

GitHub → Actions → Windows build → Run workflow → 勾选 database_tests。工作流仅在 GitHub runner 的临时目录下载 MySQL 8.0.43 与 64 位 ODBC 8.0.33，再通过现有脚本创建独立数据库执行 BackendTests，不连接作者业务库。

依赖下载或驱动安装失败时任务会明确失败，不会当作测试通过。Oracle 归档可用性、runner 环境和云端运行结果须在实际执行后确认；本地配置检查不能代替首次云端运行。

页面测试单独执行 `scripts/test-dashboard-ui.ps1`，会打开窗口，应先取得当次使用者许可。无该许可时只编译页面测试工程。

## 本地对应命令

```powershell
python scripts/check_source_encoding.py
python scripts/check_repository.py
python scripts/build_code_browser.py --check
.\scripts\check-environment.ps1 -Database
.\scriptsuild.ps1
.\scripts	est-backend.ps1
```

修改代码后先以 GBK 保存，运行 `python scripts/build_code_browser.py` 更新只读阅读页。排版可运行 `python scripts/format_sources.py --clang-format '实际路径/clang-format.exe'`，检查模式追加 --check。工具核对代码标记后才覆盖原文件，Qt 依赖不参与排版。

工作流参考：[Qt 安装 Action](https://github.com/jurplel/install-qt-action)。云端任务没有发布权限，不自动生成 Release、不推送提交、不打开生产数据库。
