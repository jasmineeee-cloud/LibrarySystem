# 校园图书馆管理系统

**C++17 · Qt Widgets · MySQL · QODBC · Windows**

一个包含管理员工作台、读者中心和游客模式的桌面图书馆管理项目。当前源码版本 **1.12.0**，提供分类导航、借还预约、可解释推荐及馆藏供需分析。

[快速开始](docs/GETTING_STARTED.md) · [使用文档](docs/INDEX.md) · [架构说明](docs/ARCHITECTURE.md) · [版本记录](CHANGELOG.md) · [验证范围](docs/VALIDATION.md)

## 界面预览

![管理员业务概览](docs/screenshots/v1.11-admin-home-1440.png)

<details>
<summary>查看读者端与登录页</summary>

![读者首页](docs/screenshots/v1.11-reader-home-1440.png)
![登录页](docs/screenshots/v1.11-login.png)

</details>

截图来自1.11.0隔离测试的虚构样例。1.12.0进一步将侧栏整理为分类导航，尚未重新进行页面验收；数字和日期以实际数据库为准。

## 功能

| 身份 | 功能 |
| --- | --- |
| 管理员 | 书目、分类、实体册、读者及账号维护；借还办理、预约取书、超期催还、公告与统计；审计、备份和恢复 |
| 读者 | 馆藏检索、自助借还、续借、预约及取消；个人记录与资料；阅读发现、预约助手、消息公告 |
| 游客 | 公开馆藏、借阅规则、公开公告及获准访问的跨馆目录 |

- **借还预约闭环**：按实体册条码管理，保留历史；校验额度、证件、超期和预约优先顺序。
- **可解释推荐**：结合兴趣、近90天借阅/预约与反馈评分，并展示推荐原因，不接大模型。
- **预约与库存助手**：本人排队位置、附带假设的等待估算和当前可借替代书；不支持可靠估计时明确提示。
- **采购辅助**：分析预约压力、周转和低流通馆藏；按预算生成参考草案，不自动下单或修改库存。
- **数据维护**：分页与后台查询、CSV/PDF导出、打印预览、事务审计及恢复到新库。

[阅读发现](docs/READING_DISCOVERY.md) · [供需分析](docs/SUPPLY_DEMAND.md) · [分类导航](docs/GROUPED_NAVIGATION.md) · [备份恢复](docs/BACKUP_RECOVERY.md)

## 运行环境与快速开始

本机已验证Windows、Qt 6.12.0 / MinGW 64位、MySQL 8兼容环境和64位MySQL ODBC驱动。源码构建额外需要Python3.9+；qmake入口为 [LibrarySystem.pro](LibrarySystem.pro)。

1. 将源码放在独立目录；准备新的空测试数据库。
2. 依次导入 [结构](database/00_schema_v2.sql) 和 [虚构样例](database/01_demo_data.sql)。已有业务库不要重复导入初始化脚本。
3. 在Windows的64位ODBC管理器配置自己的MySQL凭据，通常DSN为LibraryDSN，数据库为library_db。
4. 用Qt Creator打开工程、选择64位Kit并构建；登录页配置DSN和库名，测试连接后保存。

详细步骤见 [运行指南](docs/GETTING_STARTED.md)。已有库的审计及阅读推荐模块按对应指南显式启用。

### 虚构样例账号

| 用户名 | 初始演示密码 | 身份 |
| --- | --- | --- |
| admin | Admin@2026 | 管理员 |
| student01～student04 | Student@2026 | 学生 |
| teacher01～teacher02 | Teacher@2026 | 教师 |

仅适用于随附样例库，改过密码后使用实际密码。用户名与密码都留空进入游客。上述密码不是MySQL凭据。

## 源码编码

**所有交付C/C++源码使用GBK（Windows-936）、无BOM。** GitHub网页不保证正确解码GBK中文，本地请以GBK重新载入。构建脚本在build目录生成UTF-8临时编译副本，Qt依赖保持原编码；不要修改这些副本。

详见 [编码与增量构建说明](docs/SOURCE_ENCODING.md)。SQL、Markdown、Python和工程文件使用各自明确的编码，不随C/C++一起转成GBK。

## 目录

```text
LibrarySystem.pro        qmake入口
*service.*               业务规则与数据库查询
mainwindow* / *dialog.*  界面与交互
dashboard* / theme.*     首页与深色界面
database/                结构、约束、视图与虚构样例
docs/                    使用、设计、验证和截图
scripts/                 构建、编码、隔离测试与打包
tests/                   后台及页面专项测试
.github/                 仓库自动检查与反馈模板
```

## 验证

本地最近后台检查为240项通过；1.11.0页面专项为121项通过。1.12.0分类导航未执行页面测试，历史通过数不代表每个新版本已完整验收。[实际记录](docs/VALIDATION.md)。

```powershell
python scripts/check_source_encoding.py
python scripts/check_repository.py
.\scripts\build.ps1
.\scripts\test-backend.ps1
```

构建和数据库测试的工具路径需匹配本机。页面测试会打开窗口，须先取得当次许可。GitHub Actions仅执行编码与仓库文件检查，不代表Qt编译或数据库回归通过。

## 发布与反馈

[上传GitHub步骤](docs/GITHUB_UPLOAD.md) · [Windows运行包说明](PACKAGING.md) · [贡献说明](CONTRIBUTING.md) · [安全反馈](SECURITY.md)

运行包通过Releases附件分发，build、dist、连接配置和个人备份不进入源码提交。数据库仍需用户自行配置。

布局参考BookOrbit公开展示的视觉组织，界面围绕本项目现有业务设计，没有书籍封面或书架。外馆接口为兼容JSON接口与本地虚构演示，不声称接入真实学校；等待估算、参考价与演示罚金不等于真实服务承诺。

当前仓库未声明开源许可证，未附加MIT等授权文本。
