# 校园图书馆管理系统

基于 **C++17 · Qt Widgets · MySQL · QODBC** 的 Windows 桌面应用。围绕馆藏、读者和流通业务，实现管理员工作台、读者中心与游客访问。

[快速开始](docs/GETTING_STARTED.md) · [功能操作文档](docs/INDEX.md) · [设计说明](docs/ARCHITECTURE.md) · [验证清单](docs/VALIDATION.md)

## 界面预览

### 登录与游客入口

![登录页面](docs/screenshots/login.png)

### 管理员工作台

![管理员馆藏管理](docs/screenshots/admin.png)

<details>
<summary>展开查看读者中心和数据统计</summary>

![读者借阅中心](docs/screenshots/reader.png)

![数据统计](docs/screenshots/report-statistics.png)

</details>

截图来自本项目前期的课程演示与测试环境，使用虚构图书和读者资料。账号、时间、统计数量及部分提示可能与重新初始化后的状态不同，以当前源码和数据库为准。

## 功能

| 角色 | 可使用的功能 |
| --- | --- |
| 管理员 | 书目、分类与实体册维护；读者及账号管理；借还办理；预约队列；逾期、罚金与催还；公告、消息及统计 |
| 读者 | 馆藏检索、自助借还、续借、预约与取消；个人借阅和预约历史；资料与密码维护；公告和站内消息 |
| 游客 | 公开馆藏、借阅规则、公开公告及获准访问的跨馆目录 |

- **书目与实体册分开管理**：同一书目可以登记多个条码，借阅落实到具体实体册。
- **业务校验**：检查借阅限额、读者资格、逾期、续借次数和预约优先权。
- **预约流程**：申请、排队、到书待取、取消、过期顺延和取书衔接借阅。
- **查询统计**：借阅历史、逾期、预约记录及馆藏、热门图书、月度借还等统计。
- **跨馆目录**：支持兼容JSON的HTTP接口与本地虚构目录演示，未预置真实学校接口。

## 技术组成

| 部分 | 实现 |
| --- | --- |
| 语言与界面 | C++17、Qt Widgets、Qt Designer界面文件 |
| 构建 | qmake，入口LibrarySystem.pro |
| 数据访问 | Qt SQL、QODBC、MySQL |
| 网络与异步 | Qt Network、Qt Concurrent |
| 密码存储 | 随机盐与PBKDF2-HMAC-SHA256 |

## 快速开始

本机已验证的编译环境为 **Windows、Qt 6.12.0、MinGW 64位**。初始化脚本采用MySQL 8的utf8mb4_0900_ai_ci排序规则，需要匹配的64位MySQL ODBC驱动。

1. 获取源码，在独立MySQL测试环境准备新的空库环境。
2. 依次执行[结构脚本](database/00_schema_v2.sql)与[虚构样例脚本](database/01_demo_data.sql)。**不要在已有业务库重复导入。**
3. 在Windows的ODBC数据源管理器（64位）创建LibraryDSN，配置到library_db，使用自己的MySQL凭据测试并保存。
4. 用Qt Creator打开[LibrarySystem.pro](LibrarySystem.pro)，选择匹配的64位Kit，配置、构建并运行。

详细操作和错误排查见[从源码运行指南](docs/GETTING_STARTED.md)。程序使用DSN保存的凭据，不分发本机ODBC配置或MySQL root密码。

### 新样例库的演示账号

| 账号 | 初始演示密码 | 身份 |
| --- | --- | --- |
| admin | Admin@2026 | 管理员 |
| student01至student04 | Student@2026 | 学生读者 |
| teacher01至teacher02 | Teacher@2026 | 教师读者 |

这些账号仅适用于随附虚构样例，与MySQL账号不同。已有库修改过密码后应使用实际密码。用户名和密码均留空可进入游客模式，需要数据库的页面仍要求数据库可用。

## 代码导航

```text
LibrarySystem.pro             qmake工程入口
main.cpp                      登录与主窗口生命周期
loginwindow.* / mainwindow.*  界面和交互
database.* / schema_upgrade.* 连接与结构版本检查
session.h / authservice.*     会话和认证
bookservice.*                书目与实体册
readerservice.*               读者管理
loanservice.*                借还与预约取书
circulationservice.*         续借与预约队列
revisionservice.*            公告消息等扩展业务
revisionqueries.cpp          扩展查询
revisionui.*                 扩展界面与帮助
dataservice*.cpp             列表查询和统计
theme.*                      界面样式
database/                    初始化结构和虚构样例
docs/                        运行教程 操作指南 设计说明 截图
```

设计细节见[设计说明](docs/ARCHITECTURE.md)。

## 验证与使用范围

上传副本准备时已在本机完成源码完整性检查及Release编译。本轮文档整理验证图片和链接，不将历史测试结果表述为本轮全量回归结果。见[验证清单](docs/VALIDATION.md)。

这是课程与学习用途的桌面项目。权限主要在客户端C++服务层实施，并非独立可信的网络服务端。用于真实多用户部署前需重新设计服务端授权与数据库访问。罚金是业务记录，不是在线支付；预约到期处理依赖程序运行和刷新，不是常驻后台服务。

本仓库以源码为交付内容，本次未发布Windows二进制版本。旧安装包说明仅作归档，不表示仓库已有对应下载。

## 项目说明

本仓库用于展示个人课程项目和学习成果，功能以源码实际行为为准。尚未选择开源许可证；公开查看不代表已授予任意复制、修改和分发的许可。
