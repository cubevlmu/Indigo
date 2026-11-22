# Indigo 当前实现状态

当前里程碑为 Windows x64 上的 Contract v2 端到端验收。C#、Java、Go 生成代理通过同一个 RPC 服务执行具名记录列表查询。

| 层次 | 当前状态 |
|---|---|
| 词法与语法 | 使用 ANTLR4；声明、控制流、表达式、查询和 CRUD 有语法测试。 |
| Source → AST | 已替换 AstBuilder 占位实现，构造声明、类型、语句、表达式、查询、约束与属性；保留源码位置。 |
| 字面量与编码 | 校验 UTF-8、Unicode scalar 和转义；拒绝源文件中的原始 NUL；字符串解码，字符常量降低为 Unicode scalar。 |
| 语义分析 | 声明收集、导入解析、类型解析、符号绑定、类型检查、控制流检查和数据库语义检查已实现。 |
| SSA / SchemaIR / DbIR | 常用函数控制流、数组初始化与复合赋值、数据库 schema、查询、CRUD、事务和关联子查询已有 lowering；仍有下述语言特性缺口。 |
| SQL 生成 | SQLite / MySQL / PostgreSQL 的受支持查询、CRUD、参数绑定信息及 schema DDL 已实现。 |
| `.indi` | 支持 v1.0、v1.1、v1.2、CRC、结构与 IR 校验、可选调试位置。v1.2 保存含数组或具名记录的公开签名。 |
| Service / SDK | HTTP JSON-RPC 支持 C#、Java、Go 强类型代理和契约 JSON 导出。公开记录字段支持标量及可空标量，数组可包含可空元素。原生宿主直接链接 Runtime。 |
| 命令行 | `compile` / `verify` / `dump` 已接入完整编译链；按原始字节读取源码，递归加载相对路径导入，对重复和循环导入去重。 |
| Runtime | 单线程寄存器 VM、数组和表实体、全局 IR 存取、执行预算、宿主入口保护和一次性 init；生产代码在 `modules/runtime/src`，核心与 SQLite 驱动分离。 |
| 内存管理 | 引用计数加追踪式循环回收，支持自动安全点及显式收集；保留 VM 和宿主持有的根。受管域、native 图登记及生命周期边界见架构文档。 |
| extern / 基础库 | 自由函数和 namespace extern 的源码签名、CallExtern lowering、二进制往返及宿主绑定已贯通。indigod 可启用 Math、Text、Temporal、Collections、Convert、Console 与 Assert。 |
| SQLite 执行 | WinSQLite / SQLite 连接器、prepared statements、结果还原、事务与 savepoint、显式 schema 初始化及文件持久化已实现并测试。 |

本轮重点是恢复当前源码构建、完成前端构造并让源码验收默认运行。回归测试覆盖有效及无效源码 corpus、AST 结构、运算优先级、可省略的 for 子句、Unicode、查询及 CRUD，并检查源码生成的 IR、SQL 和二进制内容。修复了 mutation plan 序列化、字符常量类型、数组复合赋值与直接声明在 database 下的表的 check 表达式绑定问题。尚未支持的全局声明、check 约束和默认值形式会明确报错，避免静默丢失语义。

`INDIGO_BUILD_TESTS` 仍需显式设为 `ON`；开启测试后，`INDIGO_ENABLE_AST_BUILDER_ACCEPTANCE` 和 `INDIGO_ENABLE_SOURCE_SEMANTIC_ACCEPTANCE` 默认均为 `ON`。已有构建目录若缓存过 `OFF`，需要显式重新开启。

当前验收命令和结果见 [编译链验收记录](archive/compiler/VERIFICATION-COMPILER-2026-11-11.md)，测试分层见 [GoogleTest 说明](../tests/compiler/README.md)。

应用集成走独立 RPC。`Service.CSharpRpc` 使用 C# 生成代理验证 SQLite CRUD、错误和事务回滚。原生数据库集成由 `Runtime.Database.*` 验证。使用说明见 [C# SDK](SDK-CSHARP.md)、[Runtime 集成](RUNTIME-INTEGRATION.md) 和 [RPC](SERVICE-RPC.md)。

可运行示例见 [examples](../examples/README.md)，可执行 `scripts/run-examples.ps1` 一次检查基础语法、导入和 SQLite 工作流。按设计范围的完成程度、额外最小复现和后续优先级见 [完成程度评估](archive/runtime/COMPLETION-ASSESSMENT.md)。

仍需完成的工作：

- 完成语言后端缺口：全局变量 / 常量、普通结构体构造与成员访问、枚举成员源码（如 `State.Ready`）。全局声明目前在 lowering 阶段被拒绝；AST 和语义层支持不等于完整执行支持。
- 完成独立已编译模块的依赖加载和初始化顺序。公开枚举仍需定义成员、底层值及跨语言映射。
- 补齐 SchemaIR 中的 check 约束，以及非直接字面量的字段默认值（如 `-1`）；目前明确拒绝，不能生成缺失约束或默认值的二进制。
- 明确同时给定数组长度和非空初始化列表时的语义；目前拒绝这种组合。无长度的初始化列表和单独指定长度的数组可以 lowering。
- 扩充远程数据库语义覆盖、完整 decimal 运算及高级转换。[MySQL 和 PostgreSQL 驱动](DATABASE-BACKENDS.md)已通过 MSVC x64 真库 Service 验收。当前已有受管对象循环回收；未登记的 native 图、Heap 析构后仍由宿主持有的循环图不在自动收集保证内。
- 已有执行期限和协作取消，但不能强制抢占执行中的单条写语句或提交；尚无通用内存配额。nullable 实体投影需要至少一个非 nullable 字段判断 LEFT JOIN 缺失行；所有字段均 nullable 且全为 NULL 时会明确报错。
- 保持 SQL 的既有边界：嵌套 `single` 无法在可移植标量 SQL 中保持行数错误语义，因此拒绝；SQLite 不提供 Indigo schema 命名空间，重名会被诊断。

各阶段的实现与测试记录见[历史资料](archive/README.md)。后续工作以 [RPC 路线图](../tasks/plan.md)和[当前待办](../tasks/todo.md)为准。
