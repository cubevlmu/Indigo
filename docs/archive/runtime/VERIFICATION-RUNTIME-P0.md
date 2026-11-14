# Runtime P0 本机合入验收

日期：2026-11-11。来源：仓库根目录的 `Indigo_P0_Runtime_Source.zip`。

已逐文件比较压缩包与当前工作区：包新增 15 个文件，只修改根 `CMakeLists.txt` 和 `compilier/src/indigo/common.hpp` 两个既有文件。合入保留了已有前端修复，并继续修复实际构建和执行问题。

环境：Windows x64，MSVC 工具目录 `14.44.35207`，Windows SDK `10.0.26100.0`，CMake `4.4.0-rc3`，Ninja，系统 WinSQLite 的 SQLite 版本 `3.51.1`。依赖来自现有 tpkg Debug artifacts；runtime 以 `/W4 /permissive-` 编译。编译通过，仍有变量遮蔽等警告；未运行 ASan / UBSan。

## 结果与范围

| 验证 | 实际结果 |
|---|---|
| 完整仓库 Debug 构建 | 通过 |
| 完整 Debug CTest | **112/112 通过** |
| 其中 Runtime CTest | **6/6 通过** |
| 独立 Runtime Release 构建 | 通过 |
| 独立 Release CTest | **1/1 通过**：`Runtime.SQLiteSmoke` |
| Debug 编译器生成 `.indi`，Release runner 执行源码场景 | **5/5 通过** |
| 示例 `.ind → .indi → verify → IndigoRun → SQLite` | stdout 精确为 `2` |

完整 Release 编译器配置曾尝试，但 tpkg 明确拒绝将现有 Debug artifacts 用于 Release。未将其记为成功，也没有混用依赖。Release 验收使用包提供的独立 IR / runtime 构建；源码执行使用 Debug 编译器生成的相同 `.indi` 格式。

Runtime 测试：

- `Runtime.SQLiteSmoke`：手工 IR 的 binary 往返、VM 分支 / 算术 / 数组、global、extern 回调、CRUD、绑定与实体 / 记录还原、查询基数、savepoint、回滚、预算和损坏二进制；新增数组默认引用独立性和格式化 NUL 回归。
- `Runtime.SourceToSQLite`：真实源码编译后在 SQLite 内存库执行，输出 `2`。
- `Runtime.Persistence`：新进程重开文件库、重复 schema 初始化、实体查询、Unicode / 单引号 / 嵌入 NUL 的插入、筛选、更新和删除。
- `Runtime.Transactions`：return 提交，throw / rollback 撤销，函数调用产生的 savepoint，break / continue 跨事务退出；逐步检查持久化行数。源码中直接词法嵌套的 transaction 仍按原语义拒绝。
- `Runtime.Arrays`：初始化、带长度默认值、复合赋值求值顺序、append / removeAt / clear、下标 / 负长度错误、执行预算、char Unicode scalar 边界。
- `Runtime.Queries`：inner / left join、缺失实体的 many / first / single、记录投影、group / having、关联 exists / count、distinct / order / skip / take、NULL、single 基数、外键与唯一约束。

## 复现

从仓库根目录，在 Visual Studio x64 开发者命令行中运行：

```powershell
cmake -S . -B build -DINDIGO_BUILD_TESTS=ON -DINDIGO_ENABLE_AST_BUILDER_ACCEPTANCE=ON -DINDIGO_ENABLE_SOURCE_SEMANTIC_ACCEPTANCE=ON -DCMAKE_PREFIX_PATH="$PWD/.tpkg/generated/cmake"
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure

cmake -S runtime/standalone -B build/runtime-p0-standalone-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/runtime-p0-standalone-release --parallel 4
ctest --test-dir build/runtime-p0-standalone-release --output-on-failure
```

Release runner 的源码验收：

```powershell
$compiler = "$PWD/build/compilier/NeoCompiler.exe"
$runner = "$PWD/build/runtime-p0-standalone-release/runtime/IndigoRun.exe"
cmake "-DCOMPILER=$compiler" "-DRUNNER=$runner" "-DWORK_DIR=$PWD/build/runtime-p0-release-source/SourceToSQLite" -P runtime/tests/source_e2e.cmake
foreach ($scenario in @('Persistence', 'Transactions', 'Arrays', 'Queries')) {
    cmake "-DCOMPILER=$compiler" "-DRUNNER=$runner" "-DWORK_DIR=$PWD/build/runtime-p0-release-source/$scenario" "-DSCENARIO=$scenario" -P runtime/tests/source_regressions.cmake
}
```

手工示例：

```powershell
./build/compilier/NeoCompiler.exe compile examples/sqlite_runtime_demo.ind -o build/runtime-p0-demo.indi
./build/compilier/NeoCompiler.exe verify build/runtime-p0-demo.indi
./build/runtime/IndigoRun.exe build/runtime-p0-demo.indi --db Main=:memory: --schema --entry main
# 2
```

成功场景会删除其创建的临时持久化数据库；构建日志和产物在被 Git 忽略的 `build/` 下。

## 合入中修复的问题

| 根因与影响 | 修改与回归 |
|---|---|
| SDK 头文件实际位于 `um/winsqlite`，只找 import library 会导致 MSVC 找不到头文件。 | `runtime/CMakeLists.txt` 同时查找头文件与库，并传入 include 路径。Debug / Release 构建验证。 |
| `value.cpp` 的 generic lambda 使用成员 `requires` 分支在本机 MSVC 错误实例化，无法编译实体格式化。 | 改用明确的 `Value` 类型判断。实体 CLI 查询通过；NUL 输出使用 `\0` 转义。 |
| SQL 直接内联含 NUL 的文本，SQLite 解析时截断。 | `sql.cpp` 对含 NUL 的字节使用文本 hex 表达式；MySQL 的含反斜杠文本也使用 hex，避免 sql_mode 改写字节。参数仍使用 prepared bindings。`Persistence` 验证真实 SQLite CRUD，新增 gtest 验证两个方言的无 NUL SQL。 |
| LEFT JOIN 缺失实体被按非 nullable 字段逐个转换，错误抛出空值类型异常；first 又过早剥离 nullable 类型。 | 保留 nullable 投影类型，以非 nullable 字段识别缺失实体，记录字段通过基础类型读取。`Queries` 覆盖 many / first / single 缺失实体。 |
| `vector::resize(n, defaultValue)` 复制共享引用，嵌套数组的默认元素互相别名。 | 对每个数组元素独立创建默认值；smoke 验证修改一个默认子数组不会改变另一个。 |
| runtime char 转换只检查 u32 范围，仍允许 surrogate 和超过 U+10FFFF 的值。 | 增加 Unicode scalar 检查；源码 CLI 测试有效 supplementary 字符和两类非法值。 |

SQL 最小复现：`where u.name == "中\0O'Reilly"`。修复前 SQL 含原始 NUL；修复后 SQLite 使用 `(CAST(X'E4B8AD004F275265696C6C79' AS TEXT))`，MySQL 使用 `(CONVERT(X'E4B8AD004F275265696C6C79' USING utf8mb4))`。MySQL 只验证生成结果，尚无对应数据库执行器。

P0 仍采用引用计数、单线程 VM；普通 struct、完整 decimal、高级转换、源码 globals / extern lowering、tracing GC、其他数据库驱动及资源配额仍有缺口。所有字段均 nullable 的实体在全 NULL 的 LEFT JOIN 行中缺少存在性标记，会明确报错。当前边界见 [STATUS.md](../../STATUS.md)。
