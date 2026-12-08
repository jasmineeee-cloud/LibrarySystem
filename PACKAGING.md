# Windows 1.11.0 运行包

解压整个LibrarySystem-Windows-x64文件夹，然后双击LibrarySystem.exe。不要只复制exe。
首次打开在数据库连接设置中填写64位ODBC数据源名称和数据库名，点击测试连接，成功后保存。

运行包包含Qt依赖，不包含MySQL服务、MySQL ODBC驱动或个人数据。仍需自行安装64位MySQL ODBC驱动、准备数据库并配置DSN。新的空环境按database目录两份SQL的顺序初始化；不要向现有业务库重复导入。

配置保存在当前Windows用户的应用数据目录connection.ini，仅保存DSN名称和库名，不保存密码。登录页可再次修改。测试连接不会升级数据库，仅接受结构版本2。已有版本1库请先备份再按历史升级说明处理。

当前版本是Windows桌面课程项目，不是联网业务服务端。包在本机完成依赖部署与QODBC自检，未声称已在另一台未安装Qt的电脑通过完整验收。

## 从源码重新生成

在仓库根目录用PowerShell执行：

```powershell
.\scripts\build.ps1
.\scripts\package.ps1 -SkipBuild
```

默认Qt路径适用于作者本机。其他机器通过-QtRoot和-CompilerRoot指定匹配的Qt和MinGW目录。输出为dist/LibrarySystem-1.11.0-Windows-x64.zip，旁边有SHA256校验文件。



登录页的打开诊断日志按钮可定位本机日志，详见docs/DIAGNOSTICS.md。



管理员顶部备份与恢复入口可创建私人数据备份或恢复到全新库；详见docs/BACKUP_RECOVERY.md。备份文件不要上传。


支持页面顶部导出与打印可保存CSV、PDF或预览，详见docs/EXPORT_GUIDE.md。宽表PDF默认A3横向。

1.11.0首次接入已有数据库时，请先备份，再通过管理员顶部“操作审计”启用审计表；不要重新运行初始化脚本。详细说明见 docs/AUDIT_ASYNC.md。本轮只完成后台验证，未进行页面验收。

1.11.0阅读发现：管理员先备份并启用操作审计，再点击“阅读发现”启用模块；读者重新登录后可设置兴趣和查看推荐。启用后备份含15张表，详见 docs/READING_DISCOVERY.md。

1.11.0新增“预约助手”和管理员“馆藏供需”。本轮功能直接读取已有业务表，不需要再启用新表。采购方案为只读分析草案，不会下单、付款或修改库存。详见 docs/SUPPLY_DEMAND.md。

1.11.0：业务概览首页和深色界面已接入，维护功能位于“更多服务”。C/C++源码GBK无BOM；从源码构建需要Python3.9+，生成副本只放构建目录，运行包不需要Python。详见 docs/UI_HOME_REDESIGN.md、docs/SOURCE_ENCODING.md。

1.12.0：左侧改为分类导航，类目可展开/收起。使用说明见 docs/GROUPED_NAVIGATION.md。本轮没有页面测试。
