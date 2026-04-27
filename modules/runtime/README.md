# Runtime

单线程 C++20 寄存器 VM，加载经验证的 `.indi`，支持 SQLite、宿主 native 回调和受管对象循环回收。

- 生产头文件和实现统一位于 `src/indigo/runtime/`；公开 include 路径为 `indigo/runtime/...`。
- `IdRuntime`：VM、类型、Heap 和可选基础库绑定；不链接 SQLite。
- `indigo_runtime_sqlite`：SQLite 驱动，传递链接核心。使用 SQLite 的宿主链接此 target，并包含 `indigo/runtime/database/sqlite/SQLite.hpp`。
- `src/Main.cpp`：indigo 命令行，`--stdlib` 启用基础库。
- `tests/`：执行、GC、生命周期和真实源码验收。
- `standalone/`：不依赖 ANTLR 的独立运行时构建入口，可使用系统 SQLite。

目录职责、GC 算法与宿主所有权见 [架构说明](../../docs/RUNTIME-ARCHITECTURE.md)；函数和示例见 [基础库](../standardlib/ind/README.md)；实际构建结果见 [验收记录](../../docs/archive/runtime/VERIFICATION-RUNTIME-FOUNDATION.md)。
