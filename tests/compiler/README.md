# Indigo GoogleTest 与源码验收

测试直接集成在仓库中，链接 `GTest::gtest_main` 和对应的 Indigo 库。启用 `INDIGO_BUILD_TESTS` 后，vcpkg 会安装 GoogleTest。

| 测试 | 检查内容 |
|---|---|
| `lexer/` | 直接检查 ANTLR `IndigoLexer`。 |
| `parser/` | 直接检查 `IndigoParser::compilationUnit()`，包括有效和无效语法 corpus。 |
| `semantic/` | 用手工构造的 AST 检查各语义分析阶段。 |
| `frontend/ast/AstBuilderAcceptanceTest.cpp` | 基本 source → AST 验收。 |
| `frontend/ast/AstBuilderRegressionTest.cpp` | 声明、类型、属性、数据库约束、控制流、表达式优先级、查询、CRUD、Unicode 和源码位置。 |
| `frontend/semantic/SourceSemanticAcceptanceTest.cpp` | source → AST → semantic 验收。 |
| `frontend/semantic/SourceCompilerAcceptanceTest.cpp` | 源码语义错误 corpus、SSA / DbIR lowering、SQL 生成及 `.indi` 往返。 |
| `../ir/BinaryTest.cpp` | 二进制布局、损坏输入和调试信息保留 / 剥离。 |

`fixtures/` 包含 16 个 valid、10 个 syntax-invalid 和 12 个 semantic-invalid `.ind` 文件。`valid` 表示语法有效；不表示每个文件都具有完整符号环境、通过语义检查或已支持后端 lowering。

构建并运行：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DINDIGO_BUILD_TESTS=ON
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

Windows 构建环境见[项目说明](../../README.md)。`INDIGO_ENABLE_AST_BUILDER_ACCEPTANCE` 和 `INDIGO_ENABLE_SOURCE_SEMANTIC_ACCEPTANCE` 默认启用。若要只运行前端及源码验收：

```powershell
ctest --test-dir build --output-on-failure -R "^(frontend|ast_builder|source_semantic)\."
```

根构建同时注册 `tests/ir` 中的独立 IR / SQL / binary 测试。当前完整验收结果和后端限制见 [状态页](../../docs/STATUS.md) 及 [验收记录](../../docs/archive/compiler/VERIFICATION-COMPILER-2026-11-11.md)。

修复语法回归时，应按已确定的语言语义修复实现，不通过删除有效 fixture 或关闭 acceptance 来获得通过结果。
