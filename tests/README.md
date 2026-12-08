> 1.8.0 新增无界面验证：运行 `scripts/test-backend.ps1`，使用 QCoreApplication 和独立 MySQL 实例。本轮未运行下方 GUI 测试；它会操作页面，应在用户明确同意后执行。历史通过数不适用于本轮。

# 自动化测试

工程入口：tests/LibrarySystemTests.pro。Qt Test及已有业务测试源码随仓库分发。

## 运行

在仓库根目录打开PowerShell：

```powershell
.\scripts\test.ps1
```

默认工具路径与作者本机一致。其他电脑可以指定：

```powershell
.\scripts\test.ps1 -QtRoot 'D:\Qt\6.12.0\mingw_64' -CompilerRoot 'D:\Qt\Tools\mingw1310_64' -MySqlBin 'C:\Program Files\MySQL\MySQL Server 8.0\bin' -Port 13371
```

需要MySQL服务端工具、64位MySQL ODBC 8.0 Unicode Driver及Qt Test。脚本不使用现有MySQL服务或现有ODBC数据源，而是初始化一个全新数据目录，仅监听127.0.0.1的独立端口，导入虚构样例，然后执行测试。临时实例使用无密码root，仅用于本机隔离测试，不可作为业务部署方式。完成或失败后脚本关闭自己启动的进程，不停止现有MySQL服务。

结果在test-runs/随机编号/results.log，包含截图和服务器日志。测试库、日志与配置已加入.gitignore。不要将测试目录、临时实例或升级备份上传。

测试程序默认拒绝运行；仅在LIBRARY_TEST_MODE=1、LIBRARY_DATABASE以library_test_开头且LIBRARY_DSN非空时允许执行。请使用脚本，不要将这些变量指向业务实例。变量由脚本临时设置，结束后恢复。

## 覆盖内容

登录、身份与读者范围、书目实体册、读者维护、借还、续借预约、查询统计、账号分类、公告消息及扩展功能。新增配置测试覆盖默认值、读写、环境覆盖、非法库名、拒绝保存凭据字符串、只读连接检查与缺库/缺数据源错误。

GUI测试需要Windows交互桌面，不宜当作无桌面服务器上的纯命令行测试。测试包含输入与写入，不可直接在业务数据库执行。具体实际通过数见docs/VALIDATION.md。

## 单独复测备份

```powershell
.\scripts\test.ps1 -BackupOnly
```

仍然创建独立实例及新测试库，执行基础检查、分页与备份演练后提前结束，不执行后续全部业务回归。结果记录中标明本次是完整测试还是专项测试。

性能与并发专项运行方式及故障注入范围见[复测指南](../docs/PERFORMANCE.md)。

导出专项：scripts/test.ps1 -ExportOnly。包含基础前置检查，结果与PDF/CSV样例在test-runs目录。

1.11.0：业务概览首页和深色界面已接入，维护功能位于“更多服务”。C/C++源码GBK无BOM；从源码构建需要Python3.9+，生成副本只放构建目录，运行包不需要Python。详见 docs/UI_HOME_REDESIGN.md、docs/SOURCE_ENCODING.md。
