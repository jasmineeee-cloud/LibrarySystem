# 从源码运行

[项目首页](../README.md) · [文档目录](INDEX.md)

## 1 准备环境

本机验证使用Windows、Qt 6.12.0、MinGW 64位与C++17。Qt需要桌面Kit、编译器与Creator，工程依赖Widgets、SQL、Network、Concurrent模块。

另需MySQL 8兼容环境及64位MySQL Connector/ODBC。安装MySQL不等于已经安装ODBC驱动。本文针对Windows，未声称通过其他系统验证。

获取仓库：

```text
https://github.com/jasmineeee-cloud/LibrarySystem.git
```

ZIP下载后先完整解压，建议放在英文路径，例如D:/Projects/LibrarySystem。

## 2 初始化新的演示环境

1.1.0可在登录页配置DSN和库名，旧默认值仍为LibraryDSN和library_db。随附SQL默认创建library_db；若要建立另一名称的新空库，先在两份SQL的副本中统一修改库名，再在连接设置中选同一个库。不要导入覆盖已有数据。

在MySQL Workbench打开自己的测试连接，通过File → Open SQL Script依次打开执行：

1. [00_schema_v2.sql](../database/00_schema_v2.sql)：结构、约束及视图。
2. [01_demo_data.sql](../database/01_demo_data.sql)：虚构图书、读者、演示账号及业务数据。

两个脚本用于首次空环境初始化，不能反复当成更新脚本执行。第二份依赖第一份；表已存在时先核对连接和执行状态，不要直接删表重试。

运行只读语句核对：

```sql
SELECT version FROM library_db.schema_info WHERE id = 1;
SELECT COUNT(*) AS book_count FROM library_db.books;
SELECT COUNT(*) AS copy_count FROM library_db.book_copies;
```

完整导入后，结构版本应为2，初始书目10条、实体册30条。测试后数量可能变化。样例日期相对导入当天生成，逾期金额随时间变化。

## 3 配置ODBC

打开Windows开始菜单中的ODBC数据源（64位），在当前用户的用户DSN中新建已安装的MySQL数据源，建议使用Unicode驱动。

| 项目 | 内容 |
| --- | --- |
| Data Source Name | LibraryDSN |
| TCP/IP Server | 本机通常127.0.0.1，远程按实际地址 |
| Port | 通常3306，以实际服务配置为准 |
| User和Password | 自己的MySQL凭据，不是应用演示账号 |
| Database | library_db |

点击Test成功后保存。下载源码不会自动配置ODBC数据源，换Windows用户也要核对其可见性。首次启动会显示连接设置，也可点击登录页“数据库连接设置”。填写DSN名称与库名，点击测试连接，确认结构版本2后保存。修改字段后必须重新测试。配置仅在登录前修改，不会影响正在进行的操作。

## 4 构建和运行

1. Qt Creator → 文件 → 打开文件或项目 → 根目录LibrarySystem.pro。
2. 选择匹配的Desktop Qt MinGW 64位Kit，点击配置项目。
3. 构建，再点击运行或按Ctrl+R。
4. 编译失败时查看编译输出里最早的错误；连接失败时阅读登录页提示。

从Creator运行不需要原作者启动脚本或仓库不存在的release目录。直接拷贝裸exe可能缺Qt运行库，完整运行包需另行部署依赖。

使用首页演示账号登录，建议先以管理员浏览图书、读者和规则，再以student01查看个人记录。账号和密码都空可进入游客，F1查看帮助。

样例已有借阅、逾期和预约，操作被规则拒绝可能是正常结果。完整操作见[逐项测试清单](项目逐项操作测试清单.md)。

## 常见问题

| 现象 | 检查项 |
| --- | --- |
| 没有Kit | 是否安装匹配的Qt桌面库与编译器 |
| QODBC driver not loaded | Qt SQL驱动插件及运行依赖 |
| 数据源不存在 | 64位DSN、名称、当前Windows用户 |
| Access denied | MySQL账号、密码、主机授权和DSN保存内容 |
| Unknown database或缺表 | 脚本是否按顺序在正确环境完整执行 |
| 缺少结构版本记录 | schema_info和样例脚本是否完整导入 |
| 演示账号登录失败 | 已有库可能修改密码；应用账号和MySQL账号不同 |
| 外馆连接失败 | 本地演示URL不是公网接口，真实接口需配置 |

版本1连接后会执行升级逻辑，使用已有库前先备份；演示建议使用独立空环境。

## 连接配置的位置与优先级

默认配置保存在当前Windows用户的QStandardPaths::AppLocalDataLocation目录下的connection.ini。文件仅保存DSN名称和数据库名，不保存MySQL密码。取消首次设置仍可返回登录页，未保存时兼容旧默认值。

自动测试或专门启动环境可以使用LIBRARY_DSN、LIBRARY_DATABASE覆盖设置，LIBRARY_CONFIG_FILE用于指定配置文件位置。有连接覆盖变量时，界面设置禁用，避免保存后不生效。普通使用不需要设置这些变量。不要把含凭据的环境变量提交到仓库。

“测试连接”只读检查schema_info，缺少版本记录或不是版本2时提示，不创建或升级结构。原业务连接中的版本1升级逻辑保留；已有版本1库应先备份并按历史升级说明处理，不能靠初始化脚本覆盖。

1.11.0：业务概览首页和深色界面已接入，维护功能位于“更多服务”。C/C++源码GBK无BOM；从源码构建需要Python3.9+，生成副本只放构建目录，运行包不需要Python。详见 UI_HOME_REDESIGN.md、SOURCE_ENCODING.md。
