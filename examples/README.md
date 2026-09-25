# 可运行示例

## 通过 RPC 调用 SQLite

先按[仓库构建说明](../README.md#构建与运行)启用 RPC 并构建，确认二进制目录中有 `idcompiler`、`IndigoBind` 和 `indigod`。客户端需要 .NET 8 或更新的 SDK、.NET 8 运行时，以及用于启动演示的 Python 3。由仓库根目录执行：

```bash
python3 examples/rpc/run.py
```

Windows 可使用 `py -3 examples/rpc/run.py`。自定义构建目录可追加 `--bin-dir path/to/build/bin`。

脚本编译 [SQLite 业务模块](sqlite_workflow.ind)，生成 C# 代理，在本机临时端口启动独立的数据库服务。[客户端](rpc/Program.cs)通过 RPC 查询初始记录数、新增 Alice，再调用会回滚插入的事务。预期输出如下，每一步都会校验记录数：

```text
Initial users: 0
After adding Alice: 1
After rolled-back insert: 1
```

每次运行使用独立的内存数据库，脚本退出时关闭服务并清理临时构建文件。

## 本地运行时示例

从仓库根目录运行。当前 Windows Ninja 构建的工具在 `build/bin/idcompiler.exe` 和 `build/bin/indigo.exe`。

一次编译、校验并运行全部示例：

```powershell
./scripts/run-examples.ps1
# 其他构建目录：./scripts/run-examples.ps1 -BuildDir path/to/build
```

| 示例 | 演示内容 | main 的预期输出 |
|---|---|---|
| [basics.ind](basics.ind) | 数组、函数调用、循环与复合赋值 | `12` |
| [modules/main.ind](modules/main.ind) | 相对路径 import、跨文件函数调用 | `55` |
| [stdlib.ind](stdlib.ind) | Math / Text / Console / Assert，Unicode 字符串与 native 调用 | 输出 greeting、`sqrt(81) = 9`，再返回 `10` |
| [sqlite_runtime_demo.ind](sqlite_runtime_demo.ind) | 建表、事务插入、count、条件查询 | 空库中为 `2` |
| [sqlite_workflow.ind](sqlite_workflow.ind) | 插入、查询、更新、删除、显式回滚及文件持久化 | 空库中为 `1` |

脚本会检查预期结果，并用新进程重开 workflow 数据库检查保留的数据。`.indi` 输出在 `build/examples/`；脚本创建的临时数据库会自动清理。

## 手动运行

不需要数据库的示例：

```powershell
New-Item -ItemType Directory -Force build/examples | Out-Null
./build/bin/idcompiler.exe compile examples/basics.ind -o build/examples/basics.indi
./build/bin/idcompiler.exe verify build/examples/basics.indi
./build/bin/indigo.exe build/examples/basics.indi
# 12
```

SQLite 内存库：

```powershell
./build/bin/idcompiler.exe compile examples/sqlite_workflow.ind -o build/examples/sqlite_workflow.indi
./build/bin/indigo.exe build/examples/sqlite_workflow.indi --db Main=:memory: --schema
# 1
```

文件数据库可跨进程保留数据。下面的 `workflow.sqlite` 首次运行应为空；`main` 每次执行都会修改数据，`--schema` 只创建缺失结构，不清空数据库。

```powershell
./build/bin/indigo.exe build/examples/sqlite_workflow.indi --db Main=build/examples/workflow.sqlite --schema
# 首次为 1
./build/bin/indigo.exe build/examples/sqlite_workflow.indi --db Main=build/examples/workflow.sqlite --entry CountUsers
# 1
./build/bin/indigo.exe build/examples/sqlite_workflow.indi --db Main=build/examples/workflow.sqlite --entry Adults --arg 18
# 返回 Alice，年龄为 23；对象字段显示顺序不保证固定。
```

`Main` 是源代码中的逻辑数据库名，绑定路径由宿主提供。内存库只在当前进程中存在。无返回值函数在 CLI 中显示为 `null`。

尚未构建时，先按[项目说明](../README.md)通过 vcpkg 配置 CMake。Linux 上调用 `build/bin/idcompiler` 和 `build/bin/indigo`，可用 `mkdir -p build/examples` 创建输出目录。

完成程度与未实现功能见 [项目评估](../docs/archive/runtime/COMPLETION-ASSESSMENT.md)。

基础库示例需要运行器带 `--stdlib`，一键脚本已处理；可用函数和宿主绑定方法见 [基础库说明](../modules/standardlib/ind/README.md)。
