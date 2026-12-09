# 六项不足的改进与实际边界

[文档中心](INDEX.md)

## 1. 推荐效果评估

新增 scripts/evaluate_recommendations.py，对相同参与者比较规则推荐与热门推荐等算法，计算 Precision@K、Hit@K 和 NDCG@K。缺失标注、缺失前 K 名或两种算法参与者不匹配时剔除该参与者，不把未评价图书当作负例。代码已通过已知排序、缺失标注、重复输入等四项检查。

准备 UTF-8 CSV：rankings.csv 的列为 participant,algorithm,rank,book；labels.csv 的列为 participant,book,relevant。使用匿名 P01 等编号，algorithm 分别填 rules、popular，rank 从 1 开始，relevant 只能填 0 或 1。每名参与者应盲评两组候选的并集，评价时不显示算法和分数。冻结兴趣与历史后收集标注，不要将评价反馈先写回推荐系统，避免泄漏。

```powershell
python scripts/evaluate_recommendations.py work/rankings.csv work/labels.csv --k 5
```

两组应使用相同候选资格过滤：排除注销、本人在借、有效预约与隐藏图书。热门基线按历史借阅次数排序。同一参与者、同一时间快照取榜单，保存候选和参数。当前工具验证的是离线标注指标，不证明在线借阅转化，也没有制造真实效果提升百分比。真实排名和人工相关性标注尚待收集。

## 2. 大规模与并发复测

将已有可靠性专项接入 QCoreApplication 后台入口，无需页面：

```powershell
.\scripts\test-backend.ps1 -Scale
```

实际独立 MySQL 复测 272 项通过、0 失败，合成一万条书目、一万册实体册、两万条历史记录；包含同册争抢、额度竞争、重复归还、预约取书竞争、锁超时和事务失败检查。查询每种预热后测量 20 次，数据见 maturity-performance.json，结果原文见 maturity-backend-results.txt。此结果是本机指定规模的证据，不是无限规模或生产 SLA。

## 3. 部署流程

```powershell
.\scripts\demo.ps1 -CheckOnly
.\scripts\demo.ps1 -Run
```

第一条只检查环境。第二条由使用者主动执行时才打开应用：构建程序，创建专用本机端口 13373 的独立 MySQL 数据目录，导入虚构样例，通过无 DSN 连接串配置程序。关掉应用后关闭该脚本自己创建的 MySQL。无需覆盖业务库或手工配置演示 DSN，演示资料保留于被忽略的 test-runs 中；再次启动生成新的样例环境，不用于长期保存业务资料。

仍需安装 Qt、Python、MySQL 工具与 64 位 ODBC 驱动；这不是捆绑所有依赖的安装器。本轮只验证共用后台初始化与清理模块，不执行 demo 的窗口启动分支。

## 4. 服务端试验

```powershell
.\scripts\build.ps1 -Bridge
.\scripts\test-api.ps1
```

src/server/bridge.cpp 在无窗口进程中复用 AuthService、DataService、LoanService。scripts/api_server.py 提供仅绑定 127.0.0.1 的试验 HTTP 接口，数据库凭据留在进程环境中，应用账号通过 JSON 请求体传给 Qt 桥接进程，不出现在命令行或访问日志。

- GET /health：健康检查。
- POST /v1/request：JSON action 为 login、catalog、borrow；catalog 固定每页 50 条，borrow 调用现有读者自借服务。
- 每次请求重新认证；拒绝匿名、未知操作、过大请求，设置超时并限制并发。

这是可运行的本机服务端原型，桌面端目前仍直接连接数据库。尚未迁移全部桌面调用，没有远程 TLS、持久会话、分布式限流、幂等请求及服务部署验收，不应对外开放或声称已经完成生产服务端改造。完整迁移需要单独设计并逐模块替换客户端数据访问。

## 5. 工程维护

服务端复用现有业务服务，避免再实现借阅规则；新增 isolated-database.ps1，共享演示与 API 测试的隔离初始化、导入和清理逻辑。build.ps1 新增 Bridge 目标；性能专项复用已有可靠性测试，不复制同一套并发规则。新增 Python 指标边界测试；正式 C/C++ 仍以 GBK 无 BOM 保存。

## 6. 用户反馈

```powershell
python scripts/feedback.py template work/usability.csv
python scripts/feedback.py summarize work/usability.csv
```

生成包含六项任务的 UTF-8 CSV。每位实际参与者用 P01、P02 等匿名代号，记录 success（0/1）、seconds、difficulty_1_to_5 和遇到的问题。参与者应独立操作，观察者记录帮助次数，不在中途直接替其完成。初次选择 3～5 名未使用过项目的同学，完成后归纳失败任务、耗时和难度，再决定修复优先级。

工具输出逐任务完成率、中位耗时与平均难度，拒绝重复参与者/任务和非法数值；空表显示无数据，不生成假用户。不要记录密码、姓名、电话或真实借阅隐私。反馈工具和任务设计已完成，真实用户试用与问题修复需要收到实际结果后继续进行。
