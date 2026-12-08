# 参与与修改说明

本项目是Windows平台的Qt/C++图书馆管理系统。提交前先阅读README和docs/GETTING_STARTED.md。

- C/C++源码统一GBK（Windows-936）、无BOM，直接保留中文；其他文本按项目格式使用UTF-8。
- 修改原始源码，不修改build-*/utf8-source临时编译副本。构建需要Python3.9+，详见docs/SOURCE_ENCODING.md。
- 使用虚构数据和独立数据库验证，不提交真实读者资料、ODBC密码、connection.ini或备份文件。
- 描述具体问题、修改后的行为和实际验证范围；没有执行的测试明确注明。
- 提交前运行 `python scripts/check_source_encoding.py` 和 `python scripts/check_repository.py`。
- 业务改动按需运行 `scripts/test-backend.ps1`，它创建独立MySQL实例。
- 页面测试会打开Qt窗口，执行前取得当前使用者许可；不要将历史页面结果当作本次结果。

仓库当前没有声明开源许可证，本文件不授予额外使用许可。许可证由项目作者另行决定。
