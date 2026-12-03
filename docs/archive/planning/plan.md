# Runtime architecture, collection and standard library

User-authorized scope: continue the runtime, unify headers and implementation beneath `runtime/src`, split responsibilities, implement cycle-safe automatic memory management and provide a small source-usable standard library.

1. Move runtime public headers to `src/indigo/runtime`; separate type/value operations, VM register frames, database execution and transactions behind a small Runtime facade. Preserve `.indi` v1 and rerun existing execution tests.
2. Add a managed heap that retains the existing shared Value handles while tracing and reclaiming unreachable cycles. Registers, globals, returned Values and host-owned shared handles must be roots. Collect at allocation safepoints, call boundaries and heap destruction; test cycles, live roots, mixed graphs and host escape.
3. Complete the extern source-to-IR path and provide opt-in Math, Text, Console and Assert bindings with `.ind` declarations. Exercise UTF-8/NUL strings, errors and native calls through real compiled source.
4. Verify Debug full suite, standalone Release runtime, runnable examples; document module boundaries, ownership and remaining limits.

Dependencies: ownership helpers precede collection integration; extern lowering precedes source-level standard-library execution. Refactoring checkpoints precede feature changes.

Risks: native host references must not be reclaimed; no pointers into movable runtime state; no collection of partially built values; transaction cleanup must retain original exceptions. Use a stable pimpl, explicit helper classes, shared-handle root accounting and targeted execution tests. The collector is single-threaded ARC plus traced cycle collection, not a moving heap or concurrent collector.

---

# 后续开发计划：从 SQLite 执行基线到 Indigo Service

## 目标与边界

现有仓库已具备 `.ind → .indi → Runtime → SQLite` 执行链路。本轮先复验并补齐证据；这不同于首版产品验收，后者还要求同一份 C# 业务代码经 Embedded 和 RPC 得到一致的结果。

- 保留 `compilier/` 和现有 CMake 结构。Compiler 输出编译模块与公开类型元数据；Runtime 负责内部执行；Service 是唯一应用级入口；SDK 提供强类型业务 API。`IndigoRun` 仅作内部测试和诊断。
- Embedded 不启动网络服务，也不要求 JSON 往返；RPC 只是同一 Invocation API 的适配器。Service Core 不认识 HTTP 或 JSON，Runtime 不依赖 Service。
- 复用 `Runtime::load`、`Runtime::call`、`DatabaseExecutor`、`SqlGenerator` 和 SQLite 驱动。Runtime 防重入不等于线程安全；首版同一 Runtime 的执行和生命周期操作串行化。不同 Service 实例不共享 VM 或事务状态；若配置同一数据库，不能承诺业务数据隔离。

## 交付顺序

1. **SQLite 基线（T1–T2）**：重跑现有 Debug、独立 Runtime Release 和源码用例；仅补缺失的事务恢复及实例隔离回归。达到检查点后再开始 Service。
2. **一个可嵌入的业务函数（T3–T5）**：从显式导出的 SQLite 标量/Nullable 函数开始。Compiler 将模块标识、模块/Contract 版本、稳定公开函数标识、参数与返回类型写入 `.indi`；制品内部 `FunctionId` 只作执行映射。旧制品在兼容读取时视为没有导出，不能从函数名推断权限。Service 注册并调用该函数，拒绝内部函数、`init`、extern 和无效参数。Embedded 直接使用 Core。
3. **同一函数远程可调用（T6–T7）**：HTTP + JSON-RPC 复用 Core，建立认证授权、请求限制、错误映射与取消/超时。运行中取消须等事务和资源清理后才复用执行状态；取消或断线不撤销已经提交的写操作，不自动重试写操作。
4. **同一份 C# 业务代码（T8–T10）**：Service 工具链读取 Contract，生成代理、DTO 和枚举。Embedded 用小型 C ABI，明确 opaque handle、内存所有权、错误和取消；RPC 使用同一业务签名。线协议明确 64 位整数/Decimal 无损文本、DateTime 时区与精度、Binary Base64、NULL 与缺省以及数组/结构体映射。先明确支持范围，拒绝不能无损表示的类型。按产品样例补充结构体布局、枚举成员及必要的源码执行支持，不用 `object` 掩盖缺失信息。
5. **数据库扩展（后续排期）**：首版 SQLite 过关后，再单独规划 MySQL、PostgreSQL。沿现有 SQL 方言生成和驱动执行边界扩展；必须跑真实数据库行为回归，而非只验证 SQL 文本。

具体任务、依赖与检查点见 [todo.md](todo.md)。只有 T1–T2 属于下一轮建议执行的范围；其余为交付顺序，不承诺一次实现。
