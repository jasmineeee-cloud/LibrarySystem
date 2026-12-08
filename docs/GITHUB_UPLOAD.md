# 上传当前项目到已有GitHub仓库

本地目录：`D:/GitHubUpload/LibrarySystem`；当前分支main，远程origin已是 https://github.com/jasmineeee-cloud/LibrarySystem.git 。应更新这个已有仓库，不需要重新创建仓库或移除origin。

## GitHub Desktop操作

1. 打开GitHub Desktop，选择LibrarySystem。没有显示时，File → Add local repository，选择上面的本地目录，点击Add repository。
2. 用Repository → Show in Explorer核对目录，避免选中以前的旧项目副本。
3. 打开Changes，核对README、源码、database虚构样例、docs、scripts、tests和.github等变更。应包含所有新增源文件，而不只是旧文件的修改。
4. build-*、dist、test-runs、连接配置和数据库备份应被忽略；不用上传MySQL安装目录或ODBC凭据。
5. Summary填写：`完善图书馆系统功能、分类导航与GitHub项目文档`。检查后点击Commit to main。这一步只提交到本机。
6. 如果Fetch origin提示远程有新提交，先Fetch/Pull同步；出现冲突时先处理，不使用强制推送。
7. 点击Push origin，把本地提交推送到已有仓库。若页面出现的是Publish repository，先检查是否选错目录或远程配置，不要直接新建同名仓库。
8. Repository → View on GitHub，核对最新提交、README、文件目录和截图，再打开Actions查看Repository checks的运行结果。

已有代码很多尚未提交属于正常情况，本轮新增文档会与这些累计变更一起出现在Changes中。本轮没有自动暂存、提交或推送。

## 运行包单独发布

源码仓库忽略dist中的zip。希望别人下载运行时，可在GitHub的Releases创建版本v1.12.0，附上 `dist/LibrarySystem-1.12.0-Windows-x64.zip` 及对应SHA256文件，说明用户仍需MySQL和64位ODBC。该包是之前生成的程序包；本轮仅更新仓库文档，不重新改动程序版本。

Release发布前应确认源码已推送并选择相应提交。不要把含个人数据的数据库备份作为Release附件。

## 编码与许可

C/C++源码必须保持真实GBK无BOM。GitHub网页不能保证按GBK正确显示中文；本地以GBK重新载入，不能因此把团队源码改成UTF-8。编译使用build目录中的临时UTF-8副本，详见SOURCE_ENCODING.md。

当前未声明开源许可证。本轮没有代替作者添加MIT等授权文本；公开展示与是否授予他人复用权限需由作者另行决定。

## 自动检查范围

GitHub Actions配置只检查源码编码、README本地链接和仓库文件，不运行Qt编译、MySQL或页面测试。首次云端运行需推送后查看，不能把本地通过当作云端已通过。

操作参考：https://docs.github.com/en/desktop/adding-and-cloning-repositories/adding-a-repository-from-your-local-computer-to-github-desktop
Actions参考：https://github.com/actions/checkout 、https://github.com/actions/setup-python
