# 在原生程序中使用 Runtime

原生 C++ 宿主链接 `IdRuntime`，通过 `Runtime::load` 加载已编译的 `.indi` 制品。需要 SQLite 时，链接 Indigo 的 `indigo_runtime_sqlite` 驱动。

```cmake
target_link_libraries(my_app PRIVATE IdRuntime indigo_runtime_sqlite)
```

```cpp
#include <indigo/FileIO.hpp>
#include <indigo/runtime/Runtime.hpp>
#include <indigo/runtime/database/sqlite/SQLite.hpp>

#include <memory>
#include <stdexcept>
#include <vector>

indigo::Value readTotal()
{
    std::vector<indigo::u8> bytes;
    if (!indigo::readFileBytes("accounts.indi", bytes))
        throw std::runtime_error("unable to read accounts.indi");

    auto runtime = indigo::Runtime::load(bytes);
    runtime.bindDatabase("Main", std::make_shared<indigo::SQLiteConnection>(":memory:"));
    runtime.applySchema("Main");
    runtime.initialize();
    return runtime.call("ReadTotal");
}
```

每个 Runtime 实例由宿主串行调用。按源码函数名调用时，函数名必须唯一。使用标准库的模块需链接 `IdStdLib`，并在初始化前调用 `bindStandardLibrary`。跨进程应用通过 [indigod RPC](SERVICE-RPC.md) 调用公开函数。
