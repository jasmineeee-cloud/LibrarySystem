# 源码目录与阅读指南（1.13.0）

[项目首页](../README.md) · [文档目录](INDEX.md)

本轮将原来平铺在根目录的源码按职责分类，并合并部分属于同一个类、拆分过细的实现。根目录C/C++文件只保留main.cpp。主程序C/C++文件从80个减少到72个；测试源码26个，合计98个。界面.ui文件属于XML，不计入C/C++数量。

## 你可以怎样查看

1. Qt Creator打开根目录的LibrarySystem.pro，工程入口不变。
2. 如果已打开旧工程，重新运行qmake，再构建；仍显示旧路径时关闭项目后重新打开同一个.pro。
3. 按文件系统视图展开src，或用“文件→打开文件”进入下面的具体目录。Qt Creator的“源文件/头文件”是工程分类视图，可能与磁盘目录显示不同。
4. 修改源文件后保存、构建，再运行。只编辑原始src及main.cpp；build目录中的utf8-source是自动生成的临时副本。
5. C/C++原文件用GBK / Windows-936重新载入并以GBK保存，无BOM。

## 按目的找到代码

| 想了解或修改 | 代码入口 |
| --- | --- |
| 程序从哪里启动 | [main.cpp](../main.cpp) |
| 登录页面与身份验证 | [loginwindow.cpp](../src/ui/loginwindow.cpp)、[authservice.cpp](../src/core/authservice.cpp) |
| 数据库连接与设置 | [database.cpp](../src/core/database.cpp)、[connectionsettings.cpp](../src/core/connectionsettings.cpp) |
| 主窗口、页面查询刷新 | [mainwindow.cpp](../src/ui/mainwindow.cpp) |
| 图书/读者/借还按钮操作 | [mainwindow_actions.cpp](../src/ui/mainwindow_actions.cpp) |
| 报表条件、导出、详情 | [mainwindow_views.cpp](../src/ui/mainwindow_views.cpp) |
| 首页布局与分类侧栏 | [mainwindow_dashboard.cpp](../src/ui/mainwindow_dashboard.cpp)、[navigationgroups.cpp](../src/ui/navigationgroups.cpp) |
| 配色与公共样式 | [theme.cpp](../src/ui/theme.cpp) |
| 图书、读者维护规则 | [bookservice.cpp](../src/services/bookservice.cpp)、[readerservice.cpp](../src/services/readerservice.cpp) |
| 借还与预约规则 | [loanservice.cpp](../src/services/loanservice.cpp)、[circulationservice.cpp](../src/services/circulationservice.cpp) |
| 页面数据及报表SQL | [dataservice.cpp](../src/services/dataservice.cpp) |
| 公告、消息及扩展功能 | [revisionservice.cpp](../src/services/revisionservice.cpp)、[revisionui.cpp](../src/ui/revisionui.cpp) |
| 推荐与阅读发现 | src/recommendation/ |
| 供需、采购辅助与导出 | src/analytics/ |
| 备份恢复 | src/backup/ |

## 哪些文件合并了

| 原文件 | 现在的位置 |
| --- | --- |
| mainwindow_books.cpp、mainwindow_readers.cpp、mainwindow_loans.cpp、mainwindow_management.cpp | src/ui/mainwindow_actions.cpp |
| mainwindow_reports.cpp、mainwindow_export.cpp、mainwindow_details.cpp | src/ui/mainwindow_views.cpp |
| dataservice_report.cpp | src/services/dataservice.cpp |
| revisionqueries.cpp | src/services/revisionservice.cpp |
| passwordservice.cpp | src/core/authservice.cpp |

头文件继续保留，.h声明类和接口，.cpp实现功能。独立服务、界面与测试没有强行合成一个大文件。完整旧路径对照保存在[source-path-map.json](source-path-map.json)，旧版本文档里的裸文件名可按此查找。

## 用一个功能理解调用过程

例如续借：mainwindow.cpp连接按钮信号 → mainwindow_actions.cpp中的renewBook收集交互 → services/circulationservice.cpp检查规则并执行数据库事务 → 窗口刷新。

修改弹窗或按钮表现，先看ui；修改“谁能借、能续几次”等规则，继续看services；修改表结构则看database中的SQL。这轮没有执行数据库迁移，不需要重建业务库。

工程、测试包含路径和GBK临时编译副本的递归收集均已同步调整。GitHub Desktop会显示旧路径删除、新路径新增，这是搬移造成的正常差异；后续提交时将本轮源码、工程、测试与文档一起提交，避免只上传一半。本轮没有自动提交或推送。
