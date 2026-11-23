# 构建与验收

从干净的构建目录开始。按[项目说明](../README.md)准备 C++20 工具链、CMake、Ninja、JDK 和 vcpkg。RPC 测试还需 Python 3，C# 验收需要 .NET 8 SDK。

```bash
cmake -S . -B build/verify -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DINDIGO_BUILD_TESTS=ON -DINDIGO_BUILD_RPC=ON \
  -DINDIGO_BUILD_CSHARP_TESTS=ON
cmake --build build/verify --parallel
ctest --test-dir build/verify --output-on-failure
```

Windows 在 Visual Studio x64 开发者终端执行，使用对应 Shell 的环境变量和换行语法。CMake 默认下载 ANTLR 生成器，也可通过 `-DINDIGO_ANTLR_JAR=<JAR 绝对路径>` 使用本地文件。Java 和 Go 的测试选项见 [Connector 指南](SDK-CONNECTORS.md)。

测试统一位于 `tests/`，按 `compiler`、`ir`、`runtime`、`service` 和 `cli` 组织。原生用例使用 GoogleTest。CTest 负责启动 CLI、RPC 和各语言 SDK 的集成流程。

`modules/runtime/standalone` 复用 `tests/runtime`。可用 `-DGTest_DIR=<GoogleTest 的 CMake 配置目录>` 指定依赖，或用 `-DINDIGO_BUILD_TESTS=OFF` 仅构建独立运行时。

Linux x64 的 Clang Debug 主构建通过 146 项测试，包含 C#、Java、Go 代理和 YAML 控制台验收。其中包含四个命令行工具的版本查询，以及编译输出与入口或导入源码重名时的文件保护。独立 Runtime 通过 15 项测试。

MySQL 和 PostgreSQL 测试需配置专用空库。连接配置与跳过条件见[数据库后端指南](DATABASE-BACKENDS.md)。
