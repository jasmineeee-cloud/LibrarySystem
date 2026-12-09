# 从零准备环境并运行

[项目首页](../README.md) · [文档中心](INDEX.md)

## 1. 准备依赖

| 依赖 | 用途与要求 |
| --- | --- |
| Windows x64 | 当前支持的桌面环境 |
| Qt 6 + MinGW 64 位 Kit | 本机验证 Qt 6.12.0、MinGW 13.1；云端配置 Qt 6.8.3，首次结果须看 Actions |
| Qt 模块 | Widgets、SQL、Network、Concurrent、PrintSupport；测试工程还需 Qt Test |
| Python 3.9+ | qmake 调用编码转换脚本，需在 PATH 中能执行 python；运行已打包 exe 不需要 |
| MySQL 8 | 兼容 utf8mb4_0900_ai_ci、FOR SHARE 等 SQL；本机验证服务器 8.0.18 |
| 64 位 MySQL Connector/ODBC | 程序使用 QODBC；测试脚本使用 MySQL ODBC 8.0 Unicode Driver |

只下载源码不会自动安装以上依赖。项目使用 qmake，入口是 LibrarySystem.pro。

## 2. 检查工具路径

仓库根目录执行：

```powershell
.\scripts\check-environment.ps1 -Database
```

此命令只检查工具、Qt 模块和驱动，不连接或修改数据库。构建工具路径按“命令参数 → 环境变量 → tools.local.json → PATH → 常见安装目录”查找。Windows PowerShell 如提示禁止执行脚本，可在本次进程运行 `powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\check-environment.ps1 -Database`，不用更改系统永久策略。

找不到工具时复制根目录 tools.example.json 为 tools.local.json，填写实际路径，例如 QtRoot 指向包含 bin 的 mingw_64 目录，CompilerRoot 指向包含 bin 的 MinGW 目录，MySqlBin 直接指向含 mysqld.exe 的 bin 目录。示例路径不是本机安装命令。

也可以单次指定：

```powershell
.\scriptsuild.ps1 -QtRoot 'D:/Qt/6.12.0/mingw_64' -CompilerRoot 'D:/Qt/Tools/mingw1310_64'
```

环境变量分别为 LIBRARY_QT_ROOT、LIBRARY_COMPILER_ROOT、LIBRARY_MYSQL_BIN。tools.local.json 仅保存工具路径，不填密码，已被 Git 忽略。

## 3. 创建独立演示数据库

在 MySQL Workbench 打开自己的测试连接，按顺序打开并执行：

1. [00_schema_v2.sql](../database/00_schema_v2.sql)：创建 library_db、表、约束、视图和审计表。
2. [01_demo_data.sql](../database/01_demo_data.sql)：虚构书目、实体册、读者与演示账号。
3. [02_reading_discovery.sql](../database/02_reading_discovery.sql)：可选阅读推荐表；执行前选中 library_db 为默认库。

这些步骤用于新的演示环境。已有业务库不要重复初始化或删表重试；如需另一库名，应在前两份 SQL 的本地副本中统一修改，再选择同名库。旧库升级与推荐模块启用按对应功能指南处理。

```sql
SELECT version FROM library_db.schema_info WHERE id=1;
SELECT COUNT(*) FROM library_db.books;
SELECT COUNT(*) FROM library_db.book_copies;
```

新样例结构版本为 2、书目 10 条、实体册 30 条，操作后数量可能变化。

## 4. 配置 ODBC

Windows 开始菜单打开“ODBC 数据源（64 位）”，在当前用户的用户 DSN 中新增 MySQL Unicode 数据源：

| 字段 | 填写内容 |
| --- | --- |
| Data Source Name | 建议 LibraryDSN |
| TCP/IP Server | 本机通常 127.0.0.1 |
| Port | 通常 3306，以实际服务为准 |
| User / Password | 自己的 MySQL 凭据，不是应用演示账号 |
| Database | library_db，或实际库名 |

点击 Test 成功后保存。换电脑或 Windows 用户需重新检查 DSN。不要提交连接密码或个人数据备份。

## 5. 编译与登录

1. Qt Creator → 文件 → 打开文件或项目 → LibrarySystem.pro。
2. 选择匹配的 Desktop Qt MinGW 64 位 Kit，配置并构建。已有旧工程时重新运行 qmake。
3. 按 Ctrl+R 运行，登录页配置 DSN 与库名，测试成功后保存。
4. 使用 README 中的演示账号。两栏都留空可进入游客。

也可执行 `.\scriptsuild.ps1`，程序位于 build-release/release/LibrarySystem.exe；若双击缺运行库，请使用[完整运行包](../PACKAGING.md)。

C/C++ 正式源码为 GBK，无 BOM。编辑器按 UTF-8 打开时以 GBK 重新载入；不要编辑 build-*/utf8-source 中的副本。[详细编码说明](SOURCE_ENCODING.md)

## 6. 逐步体验与排错

先管理员查看书目、实体册和读者 → 读者查看个人记录 → 借还及预约 → 阅读推荐 → 管理员供需分析。具体可执行动作见[逐项清单](项目逐项操作测试清单.md)。已有样例中的逾期、停用和预约会触发正常业务限制。

| 错误 | 检查方向 |
| --- | --- |
| 没有 Kit / 编译器 | Qt 桌面组件和匹配 MinGW 是否安装 |
| python 找不到 | Python 是否在 Qt Creator 所继承的 PATH 中；安装后重启 Creator |
| QODBC driver not loaded | Qt SQL 插件、运行依赖和 64 位 ODBC 驱动 |
| 数据源不存在 | DSN 名称、64 位管理器、当前 Windows 用户 |
| Access denied | MySQL 凭据、账号权限与 DSN 保存状态 |
| Unknown database / 缺表 | 正确连接、库名和 SQL 执行顺序 |
| 数据库已存在 | 使用现有库；不要以删除业务库解决重复初始化 |
| 演示账号不对 | 初始化样例与实际库是否一致，密码是否已修改 |

连接设置只保存 DSN 名与库名；默认在当前用户的 QStandardPaths 应用数据目录。LIBRARY_DSN、LIBRARY_DATABASE、LIBRARY_CONFIG_FILE 用于专门启动环境，普通使用不需设置。测试连接只读检查结构版本，不执行初始化。
