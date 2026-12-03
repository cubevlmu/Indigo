# Runtime completion tasks

- [x] Unify production sources under runtime/src and split facade, types, VM and database responsibilities. Existing Runtime tests and examples pass; SQLite is a separate library target.
- [x] Implement managed heap cycle collection and automatic safepoints. Eight GC cases and VM/root/escape tests pass in Debug and Release.
- [x] Repair extern signature resolution and emit CallExtern from real source. Free/namespaced native calls, void/value returns, binary round-trip and errors pass. A full clean rebuild replaced stale objects with missing header dependencies.
- [x] Provide opt-in basic Math/Text/Console/Assert modules. Source and CLI tests cover Unicode, NUL, bounds/domain errors and captured output.
- [x] Enforce init host visibility and safe runtime entry. Error cleanup, move safety, simultaneous block parameter transfer and shared-connection transactions pass.
- [x] Finish Debug/Release checks and source examples; document architecture, GC ownership and standard library. Full Debug 151/151, standalone Release 14/14, ASan 14/14 and source/library/example checks pass.

---

# Indigo Service 后续任务

本轮基线实测：初始化 Visual Studio x64 开发环境后，Debug 重建成功，Runtime 21/21、全量 Debug 151/151、独立 Runtime Release 14/14 通过。`Runtime.SQLiteSmoke` 已覆盖同一实例异常回滚后继续执行事务；本轮新增的两个 Runtime 使用独立 SQLite 内存库的双向隔离断言在 Debug 和 Release 均通过。未复跑 ASan。

| 任务 | 依赖 | 验收 | 验证与代表路径 |
|---|---|---|---|
| [x] **T1. 复验 SQLite 基线** | 无 | 记录当前构建与测试实测结果；源码编译、模块验证、SQLite CRUD/查询、持久化、控制流、类型/NULL 与事务用例通过，失败和环境限制单独记录 | 全量 Debug CTest；`Runtime.SourceToSQLite`、`Runtime.Persistence`、`Runtime.Transactions`、`Runtime.Queries`；独立 Runtime Release；`runtime/tests/source_e2e.cmake`、`runtime/tests/source_regressions.cmake` |
| [x] **T2. 固定调用恢复与隔离行为** | T1 | 未提交写入失败后没有残留，同一 Runtime 下一次调用成功；独立 SQLite 库的两个 Runtime 不互见写入。已有覆盖则记录证据，不重复新增 | `Runtime.SQLiteSmoke`（含本轮隔离断言）与 `Runtime.Transactions`；`runtime/tests/runtime_smoke.cpp` |
| [x] **T3. 定义显式导出与标识** | T1–T2 | 具名模块可用 `@export` 声明普通函数；默认不导出；拒绝 init/extern、重复属性/标识、参数及匿名模块导出；重排函数不改变公开标识 | `SourceLowering` 10/10，当前配置全量 Debug 142/142；`compilier/src/indigo/ir/lowering.cpp`、`module.hpp`。导出表仅在内存 IR，持久化留给 T4 |
| [x] **T4. 持久化最小 Contract** | T3 | `.indi` 1.1 读回逻辑模块名、模块/Contract 版本、公开标识与标量/Nullable 签名；1.0 保持无导出；拒绝无效引用和版本 | 二进制往返与重算 CRC 的损坏制品用例、`NeoCompiler compile` + `verify` 通过；全量 Debug 144/144，独立 Runtime Release 14/14 |
| [x] **T5. Embedded 调用一条 SQLite 业务路径** | T4 | 宿主可注册/卸载并按公开标识调用；拦截内部函数与非法参数，串行化生命周期与执行 | `Service.EmbeddedSQLite` 真实源码集成通过；全量 Debug 145/145，独立 Runtime Release 14/14 |
| [x] **T6. 暴露同一函数的 HTTP JSON-RPC** | T5 | 环回 HTTP + Bearer token + 函数白名单；请求体/参数/队列有界；仅复用 `Service::invoke`，不提供远程模块装载或 SQL 接口 | `Service.JsonRpc` 与 `Service.EmbeddedSQLite` 通过；开启 RPC 的全量 Debug 146/146；关闭 RPC 的离线配置、构建和 Embedded 测试通过；[RPC 用法](../../SERVICE-RPC.md) |
| [x] **T7. 固定取消与错误语义** | T6 | Embedded stop token/执行期限与 RPC `timeoutMs` 共用安全点；打开的事务先清理，回滚失败隔离 Runtime；已提交写入不因断线撤回 | 受控排队、SQLite 读中断/锁等待、写入回滚和失败隔离回归通过；RPC 全量 Debug 146/146，独立 Runtime Release 14/14 |
| [x] **T8. 生成 Contract v1 的 C# 强类型业务 API** | T4–T5 | 从 `.indi` 确定性生成标量、Nullable 和 Unit 代理；无导出、损坏制品、命名冲突明确诊断 | `Service.CSharpBinding` 编译并运行生成的 .NET 8 代理，验证类型、顺序、错误与取消；全量 Debug 147/147；[C# 用法](../../SDK-CSHARP.md) |
| [x] **T9. 接通 C# Embedded Invoker** | T7–T8 | C ABI v1 不暴露 VM、HTTP 或数据库连接；通过签名校验、错误与取消映射和安全句柄调用 SQLite | `Service.EmbeddedAbi`、`Service.CSharpEmbedded` 通过：真实 CRUD、标量保真、锁等待取消与恢复、释放、隔离；Windows x64 全量 Debug 149/149 |
| [x] **T10. 接通 C# RPC Invoker** | T9 | 同一 C# 业务代码仅换 Invoker，即可在两种模式执行 CRUD；结果、业务错误和事务回滚一致，远程错误可区分 | `Service.CSharpDualMode` 真实 SQLite 双模式通过；开启 RPC 和 C# 集成的 Windows x64 全量 Debug 150/150 |

## 检查点

- [x] **T1–T2：** Runtime + SQLite 基线确认；下一项为 T3。
- [x] **T3–T5：** 真实 `.ind` 编译后，仅显式导出函数能通过 Embedded 调用。
- [x] **T6–T7：** 两种适配器共享执行路径；RPC 限制、权限、取消和回滚用例通过。
- [x] **T8–T10：** Contract v1 的同一 C# 业务代码通过 SQLite 双模式验收；公开聚合类型需另行排期。
- [x] **T11–T12：** MSVC x64 下加入可选 MySQL 和 PostgreSQL 执行后端。`Service.Database.*` 通过 SQLite、MySQL 8.0.46 与 PostgreSQL 18 真库测试；启用双驱动的全量 Debug 153/153，SQLite-only 独立 Runtime Release 14/14。见[数据库后端指南](../../DATABASE-BACKENDS.md)。

## 基线复现命令

在 Visual Studio x64 开发者环境，从仓库根运行；多配置生成器使用 `--config Debug` / `-C Debug`。

```powershell
cmake -S . -B build -DINDIGO_BUILD_TESTS=ON -DCMAKE_PREFIX_PATH="$PWD/.tpkg/generated/cmake"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure -R '^Runtime\.'
ctest --test-dir build --output-on-failure
cmake -S runtime/standalone -B build/runtime-p0-standalone-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/runtime-p0-standalone-release --parallel 4
ctest --test-dir build/runtime-p0-standalone-release --output-on-failure
```
