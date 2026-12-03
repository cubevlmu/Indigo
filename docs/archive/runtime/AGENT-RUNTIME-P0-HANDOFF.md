# Indigo Runtime P0: 本地 Agent 验收与调试任务

## 目标

基于补丁提供的第一版 Runtime，对 **Windows 10 / MSVC / CMake / tpkg** 下
`.ind -> AST -> SSA + DbIR -> .indi -> Runtime -> SQLite -> Result` 进行完整验收。
先修复运行链路的真实问题，不重做现有 IR、语言语法或 SQL 后端。

## 优先级与验收条件

### P0-A: 构建和独立运行时测试

1. 恢复 tpkg 提供的 CLI11、spdlog、ANTLR4 C++ runtime 等依赖。
2. 运行：

   ```powershell
   cmake -S . -B build -DINDIGO_BUILD_TESTS=ON -DCMAKE_PREFIX_PATH=".tpkg/generated/cmake"
   cmake --build build --config Debug --parallel 4
   ctest --test-dir build -C Debug --output-on-failure -R "^Runtime\."
   ```

3. 必须同时看到 `Runtime.SQLiteSmoke` 与 `Runtime.SourceToSQLite` 通过。
4. **避免只验独立 smoke 测试就宣告源码链路通过**：前者从手工构建的 IR
   产生 `.indi`，后者从真实 `.ind` 出发，两者覆盖范围不同。
5. 若 Windows SDK 的 WinSQLite3 fallback 不可用，优先修复 CMake 检测；
   不要将 SQLite 的 ABI、SQL 语义塞进 VM 内核。

### P0-B: 手工执行验证

```powershell
.\build\compilier\Debug\NeoCompiler.exe compile examples\sqlite_runtime_demo.ind -o demo.indi
.\build\compilier\Debug\NeoCompiler.exe verify demo.indi
.\build\runtime\Debug\IndigoRun.exe demo.indi --db Main=:memory: --schema --entry main
```

预期输出精确为 `2`。若使用 Ninja 单配置生成器，请自行调整 exe 路径。

再验证持久化：将数据库绑定换为 `test.sqlite`，分别调用 `main`、`ReadCount`、
`Adults`，重开进程后确认数据仍在。完成后清理测试数据库。

### P0-C: 对齐编译器与 Runtime 的 IR 契约

重点复核：

- `kDbQuery` 的 `resultType` 与 `DbPlan.resultMode`，尤其 `first` 的
  nullable、`single` 的 0 / 1 / 2+ 行、标量与记录投影；
- `kDbExec` 的 `SqlBind.field` 对 `new User { ... }` 生成的字段取值；
- `kNewArray` 初始化、`kArrayGet/Set`、数组复合赋值和下标边界；
- `kConvert` 对有符号/无符号、32/64 位数值、nullable 的处理；
- 基本块带参数时，跳转参数必须按**同时赋值**处理；
- `return`、`throw`、`rollback`、`break/continue` 跨越事务作用域时的
  `TxCommit` / `TxRollback` 指令数与时序；
- 跨多连接绑定、重复初始化、非法/损坏 `.indi` 加载；
- SQL 语义回归：连接、group/having、嵌套 exists/count、关联子查询、
  distinct、order/skip/take、NULL、外键与唯一约束。

### P0-D: 稳定性与风险

- 用 MSVC `/W4` 构建 Debug 和 Release，消除新增 Runtime 的编译错误。
- 如有条件使用 ASan / UBSan 验证数组与寄存器边界、溢出以及异步栈清理；
  在 Windows 也可尝试 MSVC `/fsanitize=address`。
- SQLite 的 schema 初始化失败必须避免留下不完整 DDL 变更；异常时
  SQL 事务不应仍处于活动状态。
- 测试 SQL 绑定中的单引号、Unicode 和嵌入式 NUL，确保参数不插值到 SQL。
- 检查时间长的查询和巨大结果集所需的超时、取消、内存预算接口，
  但不要为了 P0 引入通用优化器或线程调度器。

## 交付规范

- 本地 Agent 生成 `docs/VERIFICATION-RUNTIME-P0.md`，记录真实编译命令、
  MSVC/CMake/SQLite 版本、CTest 测试列表和通过/失败结果。
- 修复需写出根因、影响范围、改动文件、回归用例；不要悄悄删掉测试。
- 如果发现 SQL 方言器或 binary decoder 的确有契约问题，可修改对应模块，
  但应附带最小复现与 SQL/IR diff。
- **不要在此阶段推进 MySQL/PGSQL 实现、GC 或通用语法扩张。**
  先让 SQLite P0 可重复构建、可运行、可回归。

## 当前工作记录（提交本任务时）

- 在 Linux 上通过 `cmake -S runtime/standalone ...` 和 `ctest` 的
  `Runtime.SQLiteSmoke`；真实 SQLite 内存数据库执行成功。
- `Runtime.SourceToSQLite` 已添加至 CTest，需本地完整编译器依赖运行。
- 不宣称全套原项目或 Windows MSVC 环境已在此处验收。
