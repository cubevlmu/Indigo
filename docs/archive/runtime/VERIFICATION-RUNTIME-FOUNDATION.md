# Runtime 架构、GC 与基础库验收

日期：2026-11-11。环境：Windows x64、MSVC 14.44、Ninja、C++20、Windows SDK SQLite。此记录替代早期 P0 数量作为当前结果，不修改历史验收事实。

## 实际结果

| 范围 | 结果 |
|---|---|
| 完整清理重建的 Debug 编译器和 Runtime | 构建成功，CTest **151/151**，其中 Runtime **21/21** |
| 独立 Release Runtime | 构建成功，CTest **14/14** |
| Debug 编译器 → Release Runtime | 7 个源码场景通过：SourceToSQLite、Persistence、Transactions、Arrays、Queries、StandardLibrary.Source / Cli |
| 独立 AddressSanitizer Runtime | 构建成功，CTest **14/14**，未报告内存错误 |
| Debug 编译器 → ASan 基础库 API 测试 | 真实源码编译、native 绑定、Unicode 和异常用例通过 |
| 示例脚本 | 基础语法、import、基础库、SQLite 内存库、CRUD / rollback 和新进程持久化检查均通过 |

完整 Release 编译器仍未验收：本机 tpkg 只有 Debug 依赖产物。独立 Release/ASan 构建使用同一份 Runtime 和 IR 源码，绕过 ANTLR / CLI11，并非完整 Release 编译器构建。Windows ASan 不提供 LeakSanitizer 的泄漏结论；循环释放由 weak_ptr 失效等断言独立验证。

## 可复现命令

在 VS x64 开发者命令行、仓库根目录运行。已有 `build` 使用本机 tpkg 配置：

```powershell
cmake --build build --clean-first --parallel 4
ctest --test-dir build --output-on-failure
./scripts/run-examples.ps1

cmake -S runtime/standalone -B build/runtime-p0-standalone-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/runtime-p0-standalone-release --parallel 4
ctest --test-dir build/runtime-p0-standalone-release --output-on-failure

cmake -S runtime/standalone -B build/runtime-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo "-DCMAKE_CXX_FLAGS=/fsanitize=address /EHsc" -DCMAKE_EXE_LINKER_FLAGS=/INCREMENTAL:NO
cmake --build build/runtime-asan --parallel 4
ctest --test-dir build/runtime-asan --output-on-failure
```

ASan 运行需要 VS 工具目录中的 ASan DLL 可由 PATH 找到。第一次配置覆盖默认编译标志时漏了 `/EHsc`，导致异常析构用例失败；补回异常展开选项后，重新构建和 14 项测试全部通过。

独立构建默认没有 NeoCompiler，因此只注册 14 项无需源码编译的测试。下面可补跑源码基础库 API / CLI，用 Debug 编译器生成 `.indi`：

```powershell
$releaseRoot = "$PWD/build/runtime-p0-standalone-release"
cmake "-DCOMPILER=$PWD/build/compilier/NeoCompiler.exe" "-DTEST_RUNNER=$releaseRoot/tests/indigo_runtime_stdlib_tests.exe" "-DWORK_DIR=$PWD/build/runtime-foundation-release/stdlib-source" -DMODE=Source -P runtime/tests/stdlib_source.cmake
cmake "-DCOMPILER=$PWD/build/compilier/NeoCompiler.exe" "-DRUNNER=$releaseRoot/runtime/IndigoRun.exe" "-DREPO_ROOT=$PWD" "-DWORK_DIR=$PWD/build/runtime-foundation-release/stdlib-cli" -DMODE=Cli -P runtime/tests/stdlib_source.cmake

cmake "-DCOMPILER=$PWD/build/compilier/NeoCompiler.exe" "-DTEST_RUNNER=$PWD/build/runtime-asan/tests/indigo_runtime_stdlib_tests.exe" "-DWORK_DIR=$PWD/build/runtime-foundation-asan-stdlib" -DMODE=Source -P runtime/tests/stdlib_source.cmake
```

其余五个 Release 源码场景使用 `runtime/tests/source_e2e.cmake` 和 `source_regressions.cmake`，向 `COMPILER` 传入 Debug 编译器，向 `RUNNER` 传入上述 Release IndigoRun；后者的 `SCENARIO` 分别为 Persistence / Transactions / Arrays / Queries。

## 覆盖的行为

- GC 8 项：自循环、array/object/record 混合环与重复边、宿主根、存活子图、外部 native 图登记、自动阈值、析构收集、8001 节点的迭代图遍历。
- 生命周期 5 项：native 中主动收集时 VM 寄存器和 globals 保持存活；重入保护、移动安全、init 可见性和一次性执行；SSA 跳转参数同时赋值；返回值比 Runtime 存活更久；两个逻辑数据库共享同一 SQLite 连接时的 savepoint。
- 原有 SQLite smoke 和 5 个源码数据库场景继续通过，包括 prepared binding、结果还原、持久化、事务、数组和查询。
- 新增 2 个基础库源码测试：20 个标准函数、自由 / namespace extern、Unit / 值返回、未绑定错误、签名不符、Unicode scalar 与 UTF-8 字节数、NUL、切片越界、数学域和溢出、输出捕获、移动 Runtime、失败后继续调用。
- 编译器新增 extern 签名和 CallExtern 的 `.indi` 往返测试。

旧构建中部分对象没有头文件依赖记录，AST 布局变化后造成 extern 类型和 namespace 的异常诊断。完整清理重建后，依赖记录包含 AST 头文件，真实 extern 源码通过；测试数量也高于旧二进制所报告的 112。没有把旧二进制通过视为当前源码验收。

## 结构及边界

生产头文件和实现统一在 `runtime/src`，旧 `runtime/include` 已移除。`Runtime` 门面分离 VM、寄存器、类型/数值操作、执行预算、事务、数据库执行与堆服务；SQLite 独立为 `indigo_runtime_sqlite`，VM 核心与基础库为 `indigo_runtime`。

GC 是单线程、非移动的引用计数加追踪式循环回收。native 图必须使用 Heap 工厂或登记；Heap 析构后仍被宿主持有的循环图不再自动收集。源码 globals、普通 struct、枚举成员 lowering、稳定 C ABI、独立模块初始化、MySQL 驱动、完整 decimal、SQL deadline 和内存配额仍未完成。

详见 [架构及所有权约定](../../RUNTIME-ARCHITECTURE.md)、[基础库 API](../../../stdlib/README.md)、[完成程度评估](COMPLETION-ASSESSMENT.md)。

构建日志位于被 Git 忽略的 `build/`：`runtime-foundation-build-debug.log`、`runtime-foundation-ctest-debug.log`、`runtime-foundation-build-release.log`、`runtime-foundation-ctest-release.log`、`runtime-foundation-asan.log`。
