# 校园图书馆管理系统

**C++17 · Qt Widgets · MySQL · QODBC · Windows · v1.15.0**

面向校园借阅场景的桌面管理系统，提供管理员、读者和游客三种身份。除图书维护与借还预约外，项目重点探索三个可解释、可核对的辅助功能：

- **阅读推荐**：根据兴趣和近期借阅、预约与反馈计算推荐，展示每本书的推荐原因，无需接入大模型。
- **预约与库存助手**：查看排队位置、当前库存和可借替代书；等待时间显示估算假设。
- **馆藏供需与采购辅助**：结合预约压力、流通和库存，在预算内生成参考采购草案。

[快速开始](docs/GETTING_STARTED.md) · [文档中心](docs/INDEX.md) · [架构与代码](docs/ARCHITECTURE.md) · [版本记录](CHANGELOG.md) · [验证范围](docs/VALIDATION.md)

## 界面预览

![管理员首页与分类导航](docs/screenshots/v1.14-admin-home-1440.png)

<details>
<summary>读者首页、推荐与采购辅助</summary>

![读者首页](docs/screenshots/v1.14-reader-home-1440.png)
![阅读推荐与原因](docs/screenshots/v1.14-reader-service.png)
![馆藏供需与采购辅助](docs/screenshots/v1.14-admin-service.png)

</details>

截图使用独立数据库中的虚构样例，日期和数字随环境变化。具体页面验收记录见[验证说明](docs/VALIDATION.md)。

## 可以做什么

| 身份 | 主要操作 |
| --- | --- |
| 管理员 | 书目、分类、实体册、读者及账号维护；借还、预约取书、催还、公告、统计与导出；审计、备份恢复与采购辅助 |
| 读者 | 馆藏检索、自助借还、续借、预约与取消；个人记录、资料与消息；阅读推荐及预约助手 |
| 游客 | 公开馆藏、借阅规则、公开公告和获准访问的外馆目录 |

借阅落实到实体册条码，写入前检查身份、额度、证件、超期和预约顺序。数据查询使用后台任务；业务操作结合数据库事务与审计。桌面客户端直接连接 MySQL，没有独立 HTTP 业务服务端。

## 如何运行

**只体验程序**：从本仓库 Releases 选择已发布版本，下载完整 Windows 运行包；仍需自行准备 MySQL 和 64 位 ODBC 驱动。发布入口见[Releases](https://github.com/jasmineeee-cloud/LibrarySystem/releases)，是否已有附件以页面为准。

**从源码构建**：准备 Windows x64、Qt 6 + MinGW 64 位、Python 3.9+、MySQL 8 和 64 位 MySQL ODBC 驱动。

```powershell
.\scripts\check-environment.ps1 -Database
.\scriptsuild.ps1
```

自动识别失败时，将[tools.example.json](tools.example.json)复制为 tools.local.json，填写本机工具目录，再执行检查。该本地文件不会提交。

1. 在新的演示数据库中依次导入[结构](database/00_schema_v2.sql)、[虚构数据](database/01_demo_data.sql)，需要推荐功能时再导入[阅读模块](database/02_reading_discovery.sql)。已有业务库不要重复初始化。
2. 配置本机 64 位 ODBC 数据源；登录页填写 DSN 和库名，测试成功后保存。
3. Qt Creator 打开[LibrarySystem.pro](LibrarySystem.pro)，选择匹配的 Kit，构建并运行。

完整步骤、依赖和常见错误见[快速开始](docs/GETTING_STARTED.md)。

| 演示账号 | 初始演示密码 | 身份 |
| --- | --- | --- |
| admin | Admin@2026 | 管理员 |
| student01～student04 | Student@2026 | 学生 |
| teacher01～teacher02 | Teacher@2026 | 教师 |

仅适用于附带的虚构样例库；不是 MySQL 凭据。账号和密码都留空可进入游客。

## 代码从哪里看

```text
main.cpp                 程序入口
src/core/                连接、认证、会话、审计与异步基础
src/services/            图书、读者、借还、预约及数据查询
src/ui/                  登录、主窗口、表单、主题与分类导航
src/recommendation/      阅读推荐与阅读发现
src/analytics/           供需、采购辅助与报表导出
src/backup/              备份恢复
database/                结构、虚构样例与可选模块 SQL
tests/                   后台及页面测试
scripts/                 环境检查、构建、排版、验证与打包
docs/                    当前指南、开发说明及 archive 历史记录
```

[按功能找代码](docs/CODE_GUIDE.md) · [排版与修改约定](CONTRIBUTING.md)

**正式 C/C++ 源码为 GBK（Windows-936）、无 BOM。** GitHub 网页可能无法正确解码中文。本地以 GBK 打开；也可下载后用浏览器打开[UTF-8 源码阅读页](docs/code-browser/index.html)，直接阅读或复制中文。GitHub 文件页不会直接执行该 HTML。复制后的保存编码仍需核对。

构建脚本只在 build 目录生成 UTF-8 编译副本，不改变正式源码或 Qt 头文件编码。[编码说明](docs/SOURCE_ENCODING.md)

## 如何验证和交付

[自动检查说明](docs/CI.md) · [本地验证记录](docs/VALIDATION.md) · [打包说明](PACKAGING.md) · [发布步骤](docs/RELEASING.md)

GitHub 工作流包含仓库检查和 Windows 编译；可手动选择独立 MySQL 后台回归。云端是否通过以对应提交的 Actions 结果为准，页面验收需要另外执行。

项目用于课程学习和个人作品展示。等待估算、采购参考价及演示罚金不代表真实服务承诺；外馆接口提供兼容格式与本地样例，未声称接入真实学校。

## 权利与反馈

**保留全部权利，未采用开源许可证。** 原创内容的授权状态见[LICENSE](LICENSE)，第三方组件按[各自许可](THIRD_PARTY_NOTICES.md)处理。

[问题反馈](https://github.com/jasmineeee-cloud/LibrarySystem/issues) · [贡献说明](CONTRIBUTING.md) · [安全反馈](SECURITY.md)

## 评估与服务端试验

新增推荐指标评估、匿名可用性任务、无窗口大规模复测、独立演示启动和本机 API 原型。[使用与限制](docs/MATURITY_IMPROVEMENTS.md)。真实用户效果尚待实测，桌面客户端尚未整体迁移到 API。
