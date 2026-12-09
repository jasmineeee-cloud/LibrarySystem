# 设计与代码入口

[项目首页](../README.md) · [文档目录](INDEX.md)

## 调用关系

```mermaid
flowchart TD
    Entry[main程序入口] --> Login[登录窗口]
    Login --> Auth[AuthService认证]
    Auth --> Session[Session当前身份]
    Session --> Home[MainWindow角色界面]
    Home --> Query[DataService查询统计]
    Home --> Services[图书 读者 借还 预约 扩展服务]
    Query --> DB[Database QODBC连接]
    Services --> DB
    DB --> MySQL[(MySQL library_db)]
```

窗口负责输入和显示，业务服务检查权限与规则，数据库保存业务事实。当前桌面客户端直接连接MySQL，没有独立HTTP业务服务端。

## 数据关系

| 对象 | 职责 |
| --- | --- |
| users readers reader_types | 登录账号、读者资料和借阅规则 |
| books book_categories | 书目与分类，保存书名等公共资料 |
| book_copies | 具体实体册条码及馆藏状态，一书目可有多册 |
| loans | 读者与实体册的借阅事实，记录归还与续借 |
| reservations | 书目预约队列和取书状态 |
| announcements messages | 范围公告与个人站内消息 |
| library_sources | 外馆地址、启用状态和客户端访问限制 |
| schema_info | 数据库结构版本 |

准确字段和约束以[结构脚本](../database/00_schema_v2.sql)为准。

## 建议阅读顺序

1. [main.cpp](../main.cpp)：窗口生命周期。
2. [authservice.cpp](../src/core/authservice.cpp)和[session.h](../src/core/session.h)：身份与认证。
3. [mainwindow.cpp](../src/ui/mainwindow.cpp)：角色页面与动作入口。
4. [bookservice.cpp](../src/services/bookservice.cpp)和[readerservice.cpp](../src/services/readerservice.cpp)：基础维护与SQL。
5. [loanservice.cpp](../src/services/loanservice.cpp)和[circulationservice.cpp](../src/services/circulationservice.cpp)：流通与预约衔接。
6. [revisionservice.cpp](../src/services/revisionservice.cpp)、[revisionqueries.cpp](../src/services/revisionservice.cpp)、[revisionui.cpp](../src/ui/revisionui.cpp)：公告消息等扩展。
7. [database.cpp](../src/core/database.cpp)和[schema_upgrade.cpp](../src/core/schema_upgrade.cpp)：连接与升级。

## 实现要点

认证采用随机盐和PBKDF2-HMAC-SHA256。读者查询按当前身份过滤，服务层检查写操作资格，不能只靠隐藏按钮限制权限。

借阅落实到实体册，结合读者资格、限额、逾期和预约优先权校验；流通服务使用事务及相关行锁维护多表一致性。

预约的具体状态值见源码和表定义。刷新与程序运行期间处理队列，领取时再次检查截止时间，没有独立常驻后台服务。

连接成功后程序选定library_db，并调用ensureSchema。版本2直接使用，版本1尝试备份并增量升级，不支持的版本返回错误。升级备份可能包含密码哈希，不应上传。

保留当前源码目录布局，避免仅为展示搬动文件造成工程引用变化。真实多用户部署应另行设计可信服务端；外馆真实授权、在线支付和短信服务不在当前交付范围。


## 1.1.0连接设置

ConnectionSettings从用户INI读取DSN与库名，环境变量优先。ConnectionDialog使用Qt Concurrent异步只读探测，成功后允许保存，输入变化即取消保存资格。库名经白名单验证后引用；每个线程拥有自己的ODBC连接。测试探测独立于会执行升级的业务连接。


## 1.5.0 主窗口职责拆分

mainwindow.cpp保留组装、导航和刷新，原21个操作方法移到6个mainwindow_开头的cpp。类声明和服务边界不变，具体映射见[代码阅读指南](CODE_GUIDE.md)。
