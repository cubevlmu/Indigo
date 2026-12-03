# 编译链验收记录 — 2026-11-11

范围：本次工作区的源码构建、source → AST / semantic / IR / binary，以及命令行编译验收。运行时执行和真实数据库连接不在本次验收范围内。

环境：Windows x64、MSVC 14.44.35207 工具目录、C++20、Ninja、CMake `Debug` 构建，依赖由仓库的 tpkg 配置提供。`CMAKE_PREFIX_PATH` 指向 `.tpkg/generated/cmake`。

在 Visual Studio x64 开发者命令行中，从仓库根目录运行：

```powershell
cmake -S . -B build -DINDIGO_BUILD_TESTS=ON -DINDIGO_ENABLE_AST_BUILDER_ACCEPTANCE=ON -DINDIGO_ENABLE_SOURCE_SEMANTIC_ACCEPTANCE=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

本机开发环境初始化脚本为 `C:\Apps\VisualStudio\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64`。新建构建目录时还需要按本机安装位置传入 tpkg 的 CMake package 路径。

当前源码已完成完整清理重建。最新 Debug 全量 CTest 为 **151/151 通过**，其中 130 项为编译器 / CLI / IR 等测试，21 项为 Runtime 测试。新增源码 extern 的签名、CallExtern 和二进制往返验收。Runtime、Release 与 ASan 的当前结果见 [Runtime 基础建设验收](../runtime/VERIFICATION-RUNTIME-FOUNDATION.md)；早期合入结果保留在 [Runtime P0 记录](../runtime/VERIFICATION-RUNTIME-P0.md)。

本轮覆盖：

- 16 个 valid fixture 的 AST 构造，10 个 syntax-invalid fixture 的拒绝，以及 12 个 semantic-invalid fixture 的语义错误。valid corpus 只承诺语法有效，完整编译使用另设的自包含程序。
- AST 声明、类型后缀、属性、表字段和约束；表达式优先级、结合性、后缀访问；for 可省略子句、控制流、查询和 CRUD。
- UTF-8 校验、转义解码、无效 Unicode scalar、原始 NUL、UTF-8 字节偏移及换行位置。
- 自包含源码生成函数 SSA、分支合流、函数调用，以及数据库查询、CRUD、事务和关联子查询。
- 数组初始化的值与求值顺序；复合赋值先读取目标旧值，再计算右侧表达式，最后写回。覆盖数组下标的 `+=` / `-=` / `*=` / `/=` 及右侧修改目标的情形。
- 源码生成模块的 `.indi` 往返和 IR 校验，反序列化后生成 SQLite / MySQL SQL 及 DDL。
- `.indi` 调试信息保留与剥离。这里的 debug / release 指输出文件是否含 Debug section，不代表另做了 Release 配置的编译器构建。
- 真实 CLI 的函数和 CRUD 编译、校验与 dump；递归相对路径导入、重复路径规范化和循环导入；无效源码、缺失或非法导入路径与损坏二进制的错误返回。
- 全局声明、check 约束、非直接字面量默认值和“显式长度加非空初始化列表”的明确拒绝，防止输出悄悄丢失源码含义。

集成测试发现并修复：

- CRUD 计划没有投影，但原序列化器尝试编码默认的无效 entity source ID；现按 v1 布局编码空 record projection。
- 字符字面量原先以带引号的原文字符串进入 IR；现以 `u64` Unicode scalar 进入常量表，并在二进制往返后保持其值。
- 数组初始化列表原先未完整降低，数组下标复合赋值会遗漏读取旧值；现生成相应的数组存取和运算指令，并保留求值顺序。
- 直接声明在 database 下的表原先没有绑定 check 表达式内的字段引用；现与 schema 内的表使用一致的绑定处理。check 的 SchemaIR 表达仍待实现，lowering 会明确拒绝。
- CLI 原先只读取单个文件且会重写换行；现按原始字节加载所有导入源文件，保留源码偏移。前端诊断包含文件路径、行与列；语义诊断当前只有行与列，跨文件来源标识仍待完善。
- 原 debug-strip 测试在无指令的 block 上索引指令；现先构造真实指令再检查调试 span。

历史阶段的 59 / 63 等测试通过记录保留在对应 milestone 文档中，不用它们替代本次源码验收。当前能力边界见 [STATUS.md](../../STATUS.md)。
