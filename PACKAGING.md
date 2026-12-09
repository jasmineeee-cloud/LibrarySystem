# Windows 运行包说明（1.14.0）

完整解压 LibrarySystem-Windows-x64 文件夹，再双击 LibrarySystem.exe，不要只复制 exe。

## 运行前准备

运行包包含 Qt DLL、插件和运行库，不包含 MySQL 服务、ODBC 驱动或私人数据库。仍需安装 MySQL 8 和 64 位 MySQL ODBC 驱动、创建演示库并配置 DSN。新环境按 database 中 00、01 的顺序初始化；阅读推荐表使用 02 可选脚本。已有业务库不要重复初始化。

首次在登录页配置 DSN 和库名，点击测试连接并保存，再用演示账号登录。配置不保存 MySQL 密码。[详细步骤](docs/GETTING_STARTED.md)

## 本地打包

```powershell
.\scripts\check-environment.ps1
.\scriptsuild.ps1
.\scripts\package.ps1 -SkipBuild
.\scripts\prepare-release.ps1 -SkipBuild
```

版本号统一读取 LibrarySystem.pro。package 输出 dist/LibrarySystem-版本-Windows-x64.zip 及标准 SHA256 文本；prepare-release 将运行包、GBK 源码快照、校验值和发布说明整理到 dist/release/v版本。

Qt 路径按共享规则发现，可用 -QtRoot 和 -CompilerRoot 指定。打包需要匹配 Qt 安装根目录的 Licenses 文件夹；依赖文本与[第三方说明](THIRD_PARTY_NOTICES.md)随包保留。

打包后在清理工具链 PATH 的子进程中执行 --self-check，检查 Qt 运行库和 QODBC 插件加载。它不等于另一台干净电脑上的完整数据库与页面验收。[发布步骤](docs/RELEASING.md)

## 校验与数据

运行 `Get-FileHash '下载的zip路径' -Algorithm SHA256`，与 .sha256.txt 中的值比较。私人备份、MySQL 凭据、连接配置和本机日志不放入 Release。

原创内容保留全部权利，见 LICENSE。第三方依赖的许可与其各自义务不受该声明改变；本地打包成功不等于第三方许可审查完成。
