# Indigo 完成程度评估

评估日期：2026-11-11。依据：当前源码、[v0.1 语言设计](../design/speculations/language-spec.md)、[数据库设计](../design/speculations/database-sql-spec.md)、[宿主边界设计](../design/speculations/runtime-host-spec.md)、实际验收和下述最小复现。

## 判断

**SQLite P0 主链路已跑通，完整 v0.1 尚未完成。**

- 以“编译源码并在 SQLite 上完成常见业务流程”的 P0 范围估计，约 **85%–90%**。
- 以设计文档中的完整 v0.1 语言、SQLite / MySQL 执行、宿主接口和内存管理估计，约 **70%–80%**（本轮补齐源码 extern、循环回收和基础库后的更新）。
- 工程成熟度仍是早期可运行原型，不能据此宣称生产可用。

这些比例是基于功能范围的工程粗估，不是测试覆盖率，也不是已完成工时或剩余工时的比例。剩余 ABI、语言 lowering、驱动及资源限制工作仍可能耗时较多。OOP、泛型、多线程、CTE 等设计中明确不属于 v0.1 的功能不计入缺口；PostgreSQL 驱动也不计入本轮 v0.1 完成率。

## 各层状态

| 层次 | 判断 | 证据与限制 |
|---|---|---|
| 词法 / 语法 / AST | 大部分已完成 | 声明、表达式、控制流、查询、CRUD、属性、UTF-8 和位置已有测试；解析成功不保证后端支持。 |
| 类型与语义 | 主要流程已有实现 | 常见规则与无效源码 corpus 已测；自由 / namespace extern 签名及值 / Unit 返回已验证。 |
| 源码 → SSA / SchemaIR / DbIR | 主链路完成，存在关键缺口 | 函数、数组、extern、控制流和常见数据库操作可执行；globals、普通 struct、枚举成员值仍有缺口。 |
| `.indi` | 基础链路已完成 | 编解码、CRC、校验、调试信息及往返已有测试；不等于任意不可信输入已充分加固。 |
| SQLite 数据库流程 | P0 范围较完整 | CRUD、prepared binding、事务、持久化、join、group、子查询、分页和基数检查已执行验证；check 约束、部分默认值和少数投影边界仍未完整。 |
| MySQL | SQL 生成层已有实现 | 有生成测试；没有连接器和真实 MySQL 执行验收。 |
| VM | 核心可用 | 算术、分支、SSA 参数传递、数组、实体、调用、事务、步数限制已有执行测试；decimal、高级转换及其他边界仍需收口。 |
| 宿主接口 | C++ 初版已加强 | 源码 extern 已贯通，提供可选 20 函数基础库、重入保护和移动安全；缺稳定 C ABI、结构化错误与跨语言绑定。 |
| 模块 / init | 部分完成 | 相对路径导入可合并编译；init 成功只运行一次且禁止宿主直接调用。独立已编译模块的依赖加载和初始化顺序未完整。 |
| 内存 / 交付 | 已有循环回收，仍有边界 | 受管图 ARC 加追踪式循环回收，自动安全点及宿主根保护已测；没有 SQL deadline、内存配额、完整 Release 编译器及跨平台本机验收。 |

## 实测证据

最近一次完整清理重建后 Debug CTest：**151/151 通过**，其中 Runtime **21/21**。独立 Release Runtime **14/14**，AddressSanitizer **14/14**，并实际运行了 Debug 编译器生成 `.indi` 后交给 Release runtime 的 7 个源码场景。完整 Release 编译器因当前 tpkg 只有 Debug artifacts 尚未验收。详见 [本轮 Runtime 验收](VERIFICATION-RUNTIME-FOUNDATION.md)。

本轮新增并实际运行的 [示例脚本](../../../scripts/run-examples.ps1)：

| 示例 | 实际输出 |
|---|---|
| 基础语法、数组与函数 | `12` |
| 相对路径 import | `55` |
| Math / Text / Console / Assert | `Hello, Indigo 中😀`、`sqrt(81) = 9`、返回 `10` |
| SQLite 内存库 | `2` |
| SQLite CRUD / rollback | `1` |
| 新进程重开 workflow 数据库 | 数量 `1`，返回 Alice，年龄 `23` |

151 项测试是当前已定义场景的通过数量，不代表设计中的所有特性均有端到端覆盖。循环回收仅保证受管 / 已登记的对象图，Heap 析构后的宿主循环值生命周期需遵循 [所有权约定](../../RUNTIME-ARCHITECTURE.md)。

## 额外最小复现

下表保留早期评估复现，并标注本轮修复结果；其他语言缺口仍保留。

| 复现 | 实际结果 |
|---|---|
| `var value : int = 1`，main 返回 value | 编译失败：`global declaration lowering is not supported`。 |
| 定义 Point，`new Point { x: 1 }` 后读取 point.x | 编译失败：struct 构造和成员 lowering 被标记为 deferred。 |
| `extern func HostValue() : int`，main 调用它 | 已修复：源码 extern 签名、CallExtern lowering 与运行绑定已贯通。旧异常位置诊断来自缺少头文件依赖的陈旧对象文件；完整 clean rebuild 后消失，当前依赖已正确记录 AST 头文件。 |
| 定义 State.Ready，main 返回 State.Ready | 编译失败：错误落入 `struct field lowering is deferred`。枚举 backing type 已有 IR 表达，不代表枚举成员源码已完成 lowering。 |
| 定义无参数无返回值的 `func init()`，使用 `--entry init` | 已修复：宿主直接调用被拒绝；成功初始化仅一次，有生命周期和真实源码测试。 |

例如，枚举复现可保存为 `.ind` 后执行普通 compile：

```indigo
enum State {
    Ready = 1
}
func main() : State {
    return State.Ready
}
```

## 建议的后续顺序

1. 补语言端到端缺口：global / const、普通 struct、枚举成员 lowering；分别从真实源码编译并执行验收。
2. 完成独立模块的依赖加载与初始化顺序，再补 SchemaIR check、常量默认值和剩余 nullable 投影边界。
3. 完成 MySQL 连接器及真实数据库测试；当前 SQL 字符串测试不能替代执行验证。
4. 固定 C ABI、结构化错误 / 调试位置；继续完善资源限制、内存配额以及完整 Release / 跨平台验收。

以上为仍未完成的工作。已落地的源码重组、GC 和基础库详见 [Runtime 架构](../../RUNTIME-ARCHITECTURE.md) 和 [基础库说明](../../../stdlib/README.md)。

## 本轮整理

清理了 runtime 压缩包解压副本、失败的完整 Release 配置、一次性 Release 源码验收目录、评估用临时源码，共 4 个临时目录；移除了 9 个过期日志、差异报告或一次性示例产物。保留当前 Debug 构建、已验证的独立 Release Runtime、tpkg 依赖及 4 份最终构建 / 测试日志。

新增根 README、examples 说明和一键运行脚本。示例编译产物统一放在被 Git 忽略的 `build/examples/`，脚本只删除自己创建的临时 SQLite 文件。
