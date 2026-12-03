# Indigo

Indigo 是静态类型、数据库优先的 DSL，也是运行数据访问规则的独立服务。业务应用默认通过 RPC 调用 Indigo 导出的函数，数据库连接、SQL 执行和事务由 Indigo 服务管理。需要进程内集成的原生宿主可以直接链接 Runtime。

```text
.ind → idcompiler → .indi（公开 Contract）
业务应用 → RPC Connector → indigod → Service Core → Runtime → 数据库
原生宿主 → IdRuntime → 数据库
```

应用可使用 **C#、Java 或 Go 强类型代理**调用 `indigod`。Contract v2 增加具名记录和数组，并兼容 v1 标量调用。`indigo` 用于底层诊断。[Connector 指南](docs/SDK-CONNECTORS.md) · [数据库后端](docs/DATABASE-BACKENDS.md)

首次体验可运行 [C# 调用 SQLite 的 RPC 演示](examples/README.md#通过-rpc-调用-sqlite)，观察新增用户和事务回滚前后的记录数。

## 获取源码

```bash
git clone --branch main https://github.com/cubevlmu/Indigo.git
cd Indigo
```

V0.1.0 的使用说明和历史记录说明见[文档索引](docs/README.md)。

## 构建与运行

构建需要 C++20 工具链、CMake、Ninja、JDK 和已初始化的 vcpkg。将 `VCPKG_ROOT` 指向 vcpkg 目录。CMake 通过 [vcpkg.json](vcpkg.json) 安装 C++ 依赖，并下载与 ANTLR C++ 运行库匹配的生成器 JAR。已有 JAR 时可用 `-DINDIGO_ANTLR_JAR=/path/to/antlr-4.13.2-complete.jar` 指定。

```bash
export VCPKG_ROOT="$HOME/.local/share/vcpkg"
git clone https://github.com/microsoft/vcpkg.git "$VCPKG_ROOT"
"$VCPKG_ROOT/bootstrap-vcpkg.sh" -disableMetrics
```

从 Indigo 仓库根目录配置、构建并测试：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DINDIGO_BUILD_TESTS=ON -DINDIGO_BUILD_RPC=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

RPC 测试需要 Python 3。Windows 使用 Visual Studio x64 开发者终端、`bootstrap-vcpkg.bat` 和 PowerShell 的 `$env:VCPKG_ROOT`。.NET 8、Java、Go 连接器的测试选项见 [构建与验收](docs/TESTING.md)。

VS Code 中通过 `CMake: Select a Kit` 选择编译器，再运行 `CMake: Configure`。工作区按 Kit 和构建类型使用 `build/vscode/` 下的独立目录。工具链优先读取 `VCPKG_ROOT`，未设置时查找 `$HOME/.local/share/vcpkg`。

示例涵盖基础语法、跨文件 import、SQLite 查询、CRUD、事务回滚和文件持久化。执行命令见 [examples](examples/README.md)。

Runtime 的头文件与实现已统一放在 `modules/runtime/src/indigo/runtime/`，拆分为 VM、类型、堆回收和数据库执行模块。已提供循环 GC 和可选的 Math / Text / Console / Assert 基础库，参见 [Runtime 架构](docs/RUNTIME-ARCHITECTURE.md) 与 [基础库](modules/standardlib/ind/README.md)。

可执行文件位于 `build/bin/`。运行 `idcompiler --version`、`indigo --version`、`indigod --version` 或 `IndigoBind --version` 可查看对应工具的软件版本。完整构建中的 `indigo` 可直接执行 `.ind` 源码和已编译的 `.indi` 模块。通过 `-DINDIGO_BUILD_RPC=ON` 启用 `indigod`。

## 目录

| 目录 | 内容 |
|---|---|
| `modules/common/` | `IdCommon`，基础类型、共享 IR、.indi 读写和 SQL 生成。 |
| `modules/compiler/` | `IdCompiler` 和 `idcompiler`，ANTLR 前端、语义分析和 lowering。 |
| `modules/runtime/` | `IdRuntime` 和 `indigo`，寄存器 VM、GC 和数据库驱动。 |
| `modules/service/` | `IdService` 和 RPC 服务 `indigod`。 |
| `modules/standardlib/` | `IdStdLib` 和供源码 import 的 `.ind` 声明。 |
| `sdk/` | 绑定生成器 `IndigoBind` 和 C#、Java、Go RPC Connector。 |
| `examples/` | 可直接编译执行的 Indigo 示例及说明。 |
| `tests/` | 编译器、IR、Runtime、CLI 和 RPC 集成测试。 |
| `cmake/` | 工具链、依赖和集成测试的 CMake 脚本。 |
| `docs/` | 当前使用指南、实现状态和技术参考。历史资料集中在 `docs/archive/`。 |
| `tasks/` | 当前 RPC 路线图和待办。 |

`IdCompiler` 与 `IdRuntime` 都直接链接 `IdCommon`。`IdStdLib` 通过 Runtime 的 native 接口注册函数，`IdService` 通过它实现服务端的可选标准库绑定。独立 Runtime 构建从 `modules/runtime/standalone` 配置，复用同一组 Common 和 Runtime 源码及构建目标。

从 [文档导航](docs/README.md) 查找集成指南和技术参考。后续开发见 [路线图](tasks/plan.md)和 [任务清单](tasks/todo.md)。
