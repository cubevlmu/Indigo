# Runtime 架构与内存管理

生产头文件和实现位于 `modules/runtime/src`，跨模块 include 使用 `indigo/runtime/...`。`.indi` v1 格式不变。

## 目录和职责

```text
modules/runtime/
  src/
    Main.cpp                       indigo CLI
    indigo/runtime/
      Runtime.hpp / .cpp           宿主门面和模块生命周期
      Value.hpp / .cpp             值、共享引用和显示
      Error.hpp                   RuntimeError
      Heap.hpp / .cpp              分配登记与循环回收
      database/
        Connection.hpp            与驱动无关的连接接口
        sqlite/SQLite.hpp / .cpp   SQLite 实现
      detail/
        State.hpp                 稳定地址的内部状态
        Vm.hpp / .cpp              指令执行
        RegisterFrame.hpp / .cpp  寄存器与基本块参数传递
        ExecutionBudget.hpp      指令预算与调用深度
        TypeSystem.hpp / .cpp     常量、默认值和转换
        ValueOps.hpp / .cpp       数值/比较运算
        DatabaseExecutor.hpp/.cpp SQL 编译缓存、绑定和结果还原
        Transactions.hpp / .cpp    事务、savepoint 和异常清理
  cmake/SQLite.cmake               SQLite SDK/package 检测
  standalone/                     无 ANTLR 的独立运行时构建入口
```

原来千行的 `Runtime.cpp` 已拆开；门面只负责加载、绑定、初始化和调用，具体执行由辅助类承担。`detail/` 是内部实现，不作为稳定宿主 API。宿主按需直接包含连接接口或 SQLite 驱动头文件。

```mermaid
flowchart TD
    Host[宿主 / CLI] --> Runtime
    Runtime --> VM[VirtualMachine]
    VM --> Frame[RegisterFrame / ExecutionBudget]
    VM --> Types[TypeSystem / ValueOps]
    VM --> Heap[Heap]
    VM --> DB[DatabaseExecutor]
    DB --> Tx[Transactions / TransactionCheckpoint]
    DB --> Connection[DatabaseConnection]
    Connection --> SQLite[SQLiteConnection]
    Std[基础库回调] --> Runtime
```

`Runtime` 用 pimpl 持有状态，移动 Runtime 不会让 TypeSystem、VM、数据库执行器之间的引用悬空。VM 的 global 和 native 回调先析构，Heap 最后处理剩余环。

CMake 分为 `IdRuntime` 核心与 `indigo_runtime_sqlite` 驱动两个 target：核心不链接 SQLite，运行器和数据库测试显式链接驱动。完整配置仍构建 SQLite 驱动；独立构建入口继续使用同一份 runtime 源码。

## 现在的 GC

**已实现：引用计数加追踪式循环回收。** 它是非移动、单线程的循环收集器，不是并发或分代 GC。字符串和 bytes 保持普通值所有权；需要追踪的是 ArrayData、ObjectData 和 RecordData 之间的共享引用。

Heap 只保存弱引用登记，不延长对象生命周期。无环对象在最后一个共享持有者释放时直接销毁。收集循环时：

1. 锁住已登记对象，并发现仍存活父对象中的新子对象；每个对象只保留一个收集器临时强引用。
2. 统计图内每条强引用边，包括重复边和自循环。
3. 若共享持有计数大于“图内入边数 + 一个收集器引用”，该对象具有外部根；从这些根迭代标记可达对象。
4. 清空未标记节点的边，打破孤立循环，再释放收集器临时引用。

VM 寄存器、globals、native 回调捕获的共享值、返回结果和宿主保留的 Value / shared_ptr 都会自然成为根。不会根据宿主不可见的裸指针猜测所有权。

自动回收发生在受管分配阈值达到后的下一条 VM 指令边界、宿主调用/初始化结束或异常退出、Heap 析构。默认阈值为 256 次登记。分配函数本身不执行收集，因此不会在值构造到一半时清空其内容。

```cpp
#include "indigo/runtime/Runtime.hpp"

auto vm = indigo::Runtime::load(binaryBytes);
vm.heap().setCollectionThreshold(128);
auto value = vm.call("main");
auto stats = vm.collectGarbage();
// value 仍是根。stats.examined / collected / remaining 是对象数，不是字节数。
```

`collected` 统计本次显式清理的不可达图节点；此前已被引用计数销毁的对象不计入该数字。

## Native / 宿主的所有权约定

创建受管引用对象应使用 `vm.heap().makeArray()`、`makeObject()`、`makeRecord()`。外部自己构造的完整图可用 `heap.adopt(value)` 登记。Runtime 自动 adopt 传入参数与 native 回调返回的图。

宿主若直接修改一个受管对象，加入自己用 `std::make_shared` 创建的子图，应在释放最后一个可达父句柄前再次 adopt，或直接使用 Heap 分配子节点。否则该子图可能从未被登记，无法承诺循环回收。

返回值可以安全地比 Runtime 活得更久，析构不会清空仍有宿主根的值。但 Heap 析构后不再有该域的自动循环收集；需要回收循环图的宿主，应先释放图的宿主根并在 Heap 仍存活时 collect。裸指针不构成 GC 根，且 Runtime、Heap 和可变对象图都应在同一线程访问。

此实现没有对象移动、分代、内存字节配额或后台线程。Windows ASan 检查不能代替 LeakSanitizer；循环确实被释放由 weak_ptr 失效等专项断言验证。

## 执行和事务约定

- 同一个 Runtime 不允许 native 回调再次进入其 `call` / `initialize`，避免预算重置及事务状态混淆；内部 Indigo 函数调用仍由 VM 正常支持递归。
- 执行中不能修改宿主绑定或指令预算；`collectGarbage` 可在 native 回调中运行，活动寄存器仍为根。
- `init` 初始化成功后仅运行一次，不能通过宿主 `call("init")` 或 CLI `--entry init` 调用。独立多模块的依赖加载和依赖初始化顺序仍需另行完成。
- `RegisterFrame` 先复制整组跳转实参，再写入目标块参数，保持 SSA 同时赋值语义。
- `TransactionCheckpoint` 保证调用/初始化返回时事务深度恢复；异常仅回滚该检查点内创建的帧。
- savepoint 嵌套按实际连接身份判断，两个逻辑数据库绑定同一连接也不会重复执行顶层 BEGIN。

基础库见 [stdlib](../modules/standardlib/ind/README.md)，本轮实际验证见 [验收记录](archive/runtime/VERIFICATION-RUNTIME-FOUNDATION.md)。
