# 第三方依赖与参考说明

本项目原创部分保留全部权利，见[LICENSE](LICENSE)。第三方组件仍遵守其各自许可；本文件不将第三方内容重新授权。

| 组件或参考 | 用途 | 许可与来源 |
| --- | --- | --- |
| Qt 6 | Widgets、SQL/QODBC、Network、Concurrent、PrintSupport | 按实际安装包的商业或开源许可；[Qt 许可说明](https://doc.qt.io/qt-6/licensing.html) |
| MinGW/GCC 运行库 | Windows 编译与运行 | 按对应工具链的许可及运行库例外；[GCC 许可](https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html) |
| MySQL Server、Connector/ODBC | 本机数据库与连接驱动，运行包不附带安装程序 | 按各自发行包许可；[MySQL 法律说明](https://www.mysql.com/about/legal/) |
| Python、clang-format | 构建时编码转换及可选排版工具，不随程序捆绑 | [Python](https://docs.python.org/3/license.html)、[LLVM](https://llvm.org/LICENSE.txt) |
| BookOrbit | 仅作页面视觉组织参考 | 未捆绑其源码、封面、商标或素材；项目界面围绕本系统业务实现 |

## 分发运行包

程序动态链接 Qt，打包脚本将本机 Qt 安装根目录的 Licenses 文本一并复制进 third-party-licenses，保留 Qt DLL 和插件为独立文件。发布者需核对实际 Qt/MinGW 发行方式及对应许可义务，不能用本项目的“保留全部权利”覆盖依赖许可。

Qt 源码可从[官方归档](https://download.qt.io/archive/qt/)按运行包的 Qt 版本查找；本项目的 GBK 源码构建方式见 docs/SOURCE_ENCODING.md。打包并不自动完成第三方许可审查。当前发布材料应保留上述说明和随包许可文本。
