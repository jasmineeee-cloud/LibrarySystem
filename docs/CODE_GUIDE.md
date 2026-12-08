# 1.5.0 主窗口代码阅读指南

[项目首页](../README.md) · [文档目录](INDEX.md)

这一轮按职责拆分主窗口实现，保留MainWindow类、信号槽、控件名称、服务接口与数据库结构。新增文件仍在原工程目录，无需手工复制或建立新工程。

## 从哪里开始看

Qt Creator打开根目录LibrarySystem.pro。主程序和tests/LibrarySystemTests.pro都已登记新增源码。打开后展开源文件即可查看。

| 文件 | 负责内容 | 可以从哪个方法开始 |
| --- | --- | --- |
| [mainwindow.cpp](../mainwindow.cpp) | 窗口组装、导航、查询刷新和操作按钮状态 | 构造函数、reload、updateActions |
| [mainwindow_books.cpp](../mainwindow_books.cpp) | 选择书目、编辑、实体册窗口、注销 | editBook、manageCopies |
| [mainwindow_readers.cpp](../mainwindow_readers.cpp) | 选择读者、编辑、暂停恢复、注销 | editReader、changeReaderState |
| [mainwindow_loans.cpp](../mainwindow_loans.cpp) | 借还窗口、续借、预约取消和取书 | returnBook、renewBook、cancelReservation |
| [mainwindow_management.cpp](../mainwindow_management.cpp) | 本人密码和分类维护 | changePassword、editCategory |
| [mainwindow_reports.cpp](../mainwindow_reports.cpp) | 报表控件配置、日期启用及筛选值收集 | configureReports、reportFilter |
| [mainwindow_details.cpp](../mainwindow_details.cpp) | 双击只读详情、公告消息详情分流 | showDetails |
| [mainwindow.h](../mainwindow.h) | 同一个MainWindow类的声明及成员 | private方法与界面成员 |

## 一个功能怎样追代码

以续借为例：构造函数把按钮clicked连接到renewBook；renewBook在mainwindow_loans.cpp中显示确认并调用CirculationService；circulationservice.cpp检查身份、次数、逾期和预约，再更新数据库；返回后窗口reload刷新。

以图书编辑为例：构造函数连接编辑按钮；mainwindow_books.cpp中的editBook打开BookDialog；bookdialogs.cpp负责收集表单，bookservice.cpp负责权限、规则和保存；成功返回主窗口后保留条件并刷新。

报表不是mainwindow_reports.cpp自己查数据库。该文件收集界面条件，reload将条件交给DataService::report，具体SQL仍在dataservice_report.cpp。

## 为什么拆成多个cpp仍是同一个窗口

mainwindow.h声明类有哪些方法，各个cpp通过MainWindow::方法名提供实现。构建器把这些cpp分别编译并链接到同一程序。不是新增六个窗口，也不需要复制一套MainWindow类。

修改某项操作时优先进入对应文件；修改业务资格或事务规则时继续追到service，避免只改界面按钮。新增cpp必须登记到.pro，否则可能出现链接找不到函数。

## 本轮保持的边界

本轮搬移21个原有方法到6个职责文件，逐个核对搬移前后方法内容相同。mainwindow.cpp保留4个方法，现为207行。业务SQL、权限和事务规则未因拆分而更改，未执行数据迁移。

构造函数仍包含界面组装，RevisionUi等其他大模块也仍可继续细分；本轮不是完整架构重写。测试与运行方式不变，结果记录在[验证说明](VALIDATION.md)。GitHub没有自动提交或推送。
