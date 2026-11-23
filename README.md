# 图书馆管理系统

使用 C++、Qt Widgets 和 MySQL 实现的桌面课程项目。通过 QODBC 访问数据库。

## 功能

- 管理员和读者登录、游客访问、账号及读者资料管理。
- 图书分类、书目和实体册管理、条件检索。
- 借书、还书、续借、预约、取消预约和预约取书。
- 逾期与罚金、催还、公告、站内消息、统计报表。
- 跨馆目录接口配置与查询；真实外部接口需另行配置。

## 开发环境

本机使用 Qt 6.12.0、MinGW 64 位、C++17。数据库脚本使用 MySQL 8 的 utf8mb4_0900_ai_ci 排序规则，连接需要 64 位 MySQL ODBC 驱动。

## 从源码运行

1. 在独立测试环境准备 MySQL 和 64 位 MySQL ODBC 驱动。
2. 确认该环境中不存在需要保留的同名 library_db 数据；database/00_schema_v2.sql 仅用于新的空库。已有库不要重复导入。
3. 在空环境依次执行 database/00_schema_v2.sql、database/01_demo_data.sql。
4. 打开 Windows 的 ODBC 数据源管理器（64 位），创建用户数据源 LibraryDSN，配置主机、端口、数据库 library_db 和自己的 MySQL 用户及密码；Test 成功后保存。
5. 在 Qt Creator 打开 LibrarySystem.pro，选择匹配的 64 位 MinGW Kit，配置并构建，然后运行。
6. 源码使用 DSN 中保存的凭据，不需要把 MySQL 密码写入源码。数据库名 library_db 在 database.cpp 中明确选择。

初始化演示账号请核对 database/01_demo_data.sql 和 docs/README.md。它们是应用演示账号，不是 MySQL root 账号，已修改密码的现有数据库须使用实际密码。

## 文件结构

- 根目录 .cpp、.h、.ui：应用源码与窗口。
- LibrarySystem.pro：qmake 工程入口。
- database/：建表和样例数据脚本。
- docs/：原工程使用指南、需求对照和逐项测试清单。

## 说明

这是上传前整理的源码副本，不包含编译结果、Windows 安装包、本机 ODBC 设置或真实数据库备份。docs 中保留的旧使用指南可能提到本机启动脚本或运行包；本仓库从源码运行时以本页为准。

数据库连接成功时程序可能执行已有的结构检查与升级逻辑。测试新环境请使用独立空数据库环境，避免直接连到重要数据。

本次整理验证以随附准备记录为准；历史测试记录不表示在每台电脑上都完成了相同验证。
