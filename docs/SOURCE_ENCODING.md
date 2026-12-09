# 源码编码与构建方式

本项目自1.11.0交付起，main.cpp、src及tests目录中的C/C++源码统一使用真实GBK（Windows-936），无BOM，直接保留中文正文、注释和界面文字。没有将中文改写为Unicode转义。SQL、Markdown、Python、qmake工程和.ui XML继续各自的UTF-8格式，不做盲目转码。

## 编译为什么使用临时副本

Qt头文件、moc/uic生成文件与第三方依赖使用UTF-8。本项目没有给整个编译器添加全局GBK输入参数，而是在qmake工程末尾引入 scripts/source_encoding.pri：

1. 使用Python严格读取交付源文件的GBK字节。
2. 在当前构建目录的 utf8-source 子目录生成UTF-8临时编译副本，保持原相对目录。
3. 编译器和moc使用这些临时副本，Qt依赖保持原有编码。
4. Makefile中为每个副本建立对原文件的显式依赖，修改GBK源码后普通make构建也会更新副本；原子替换避免并行编译读到半写文件。

构建需Python 3.9及以上，脚本只使用标准库，不需要额外pip依赖。运行打包后的exe不需要Python。

## 在Qt Creator中编辑

使用 LibrarySystem.pro 构建。需要修改的交付源码是main.cpp、src及tests目录里的GBK文件；工程的DISTFILES也列出原文件。不要编辑 build-*/utf8-source 下的编译副本，它们会自动更新和覆盖。

编辑器若按UTF-8读取原文件，请通过编码选择功能，以GBK / Windows-936 / CP936重新载入，并保持GBK保存。不能保证第三方工具使用错误编码时仍正确显示。不要因为仓库网页显示异常就擅自将团队源码改成UTF-8。

Git没有启用working-tree-encoding自动转码，交付/提交文件仍应核对实际GBK字节，而非仅看编辑器状态栏。暂未为本轮制作Gitee网页复制页，因为本轮不涉及复制上传。

## 实际验证

运行 `python scripts/check_source_encoding.py`，严格检查无BOM、GBK解码、无替换字符、无损往返及中文样例，生成 docs/source-encoding-validation.json，包含每个源文件的SHA256。

1.11.0主程序与页面测试工程通过临时UTF-8副本编译成功；Qt界面截图的中文可读。额外修改mainwindow_dashboard.cpp中的中文注释后，不运行qmake，直接执行make，已验证原文件依赖触发副本更新、重新编译和链接。全局Qt依赖未添加GBK输入参数。
