#include "indigo/frontend/Frontend.hpp"
#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Function.hpp"
#include "indigo/ir/Id.hpp"
#include "indigo/ir/Module.hpp"
#include "indigo/ir/Type.hpp"
#include "indigo/ir/Validator.hpp"
#include "indigo/ir/Lowering.hpp"
#include "indigo/ir/Sql.hpp"
#include "indigo/semantic/Context.hpp"
#include "indigo/semantic/DeclarationCollector.hpp"
#include "indigo/semantic/ImportResolver.hpp"
#include "indigo/semantic/SymbolBinder.hpp"
#include "indigo/semantic/TypeResolver.hpp"
#include "indigo/semantic/ControlFlowChecker.hpp"
#include "indigo/semantic/TypeChecker.hpp"
#include "indigo/semantic/DatabaseSemanticChecker.hpp"
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>

using namespace indigo;

static bool analyze(AstModule &module, SemanticContext &sem,
             std::string_view path = "test.ind")
{
    bool ok = DeclarationCollector(sem).collect(module, path);
    if (ok)
        ok = ImportResolver(sem).resolveAll();
    if (ok)
        ok = TypeResolver(sem).resolveAll();
    if (ok)
        ok = SymbolBinder(sem).bindAll();
    if (ok)
        ok = TypeChecker(sem).checkAll();
    if (ok)
        ok = ControlFlowChecker(sem).checkAll();
    if (ok)
        ok = DatabaseSemanticChecker(sem).checkAll();
    return ok && !sem.diagnostics().hasErrors();
}
static std::string diagnostics(SemanticContext &sem)
{
    std::string out;
    for (const auto &d : sem.diagnostics().all())
        out += d.message + "\n";
    return out;
}
static testing::AssertionResult compile(std::string_view source, Module &out)
{
    AstArena arena;
    auto parsed = parseSource(source, arena);
    if (!parsed.ok()) {
        auto failure = testing::AssertionFailure();
        for (const auto &d : parsed.diagnostics)
            failure << d.message << '\n';
        return failure;
    }
    SemanticContext sem;
    if (!analyze(*parsed.module, sem))
        return testing::AssertionFailure() << diagnostics(sem);
    LoweringContext context(out, sem);
    SchemaLowerer schema(context);
    FunctionLowerer functions(context);
    if (!schema.lower() || !functions.declareFunctions() || !functions.lowerFunctions()) {
        auto failure = testing::AssertionFailure();
        for (const auto &d : schema.issues())
            failure << d.message << '\n';
        for (const auto &d : functions.issues())
            failure << d.message << '\n';
        return failure;
    }
    auto issues = Validator{}.validate(out);
    if (!issues.empty())
        return testing::AssertionFailure() << issues.front().message;
    return testing::AssertionSuccess();
}


TEST(SourceCompiler, SemanticInvalidCorpusProducesErrors)
{
    for (const auto &entry : std::filesystem::directory_iterator(
             std::filesystem::path(INDIGO_TEST_FIXTURE_DIR) / "semantic_invalid")) {
        if (entry.path().extension() != ".ind")
            continue;
        SCOPED_TRACE(entry.path().filename().string());
        std::ifstream input(entry.path(), std::ios::binary);
        const std::string source{std::istreambuf_iterator<char>(input), {}};
        AstArena arena;
        auto parsed = parseSource(source, arena);
        ASSERT_TRUE(parsed.ok());
        SemanticContext sem;
        EXPECT_FALSE(analyze(*parsed.module, sem));
        EXPECT_TRUE(sem.diagnostics().hasErrors());
    }
}

TEST(SourceCompiler, ArithmeticControlFlowAndBinaryRoundTrip)
{
    Module module;
    ASSERT_TRUE(compile(R"(
func Add(a : int, b : int) : int {
    return a + b
}
func Sum(n : int) : int {
    var total = 0
    for var i = 0; i < n; i++ {
        if i == 2 {
            continue
        }
        total += Add(i, 1)
    }
    while total > 100 {
        total -= 10
    }
    return total
}
)",
                        module));
    ASSERT_EQ(module.functions.size(), 2u);
    EXPECT_EQ(module.string(module.functions[0].name), "Add");
    EXPECT_GT(module.functions[1].blocks.size(), 3u);
    bool call = false, merge = false;
    for (const auto &block : module.functions[1].blocks) {
        merge |= !block.parameters.empty();
        for (const auto &instruction : block.instructions)
            call |= instruction.opcode == Opcode::kCall;
    }
    EXPECT_TRUE(call);
    EXPECT_TRUE(merge);
    const auto debug =
        deserialize(serialize(module, {.includeDebug = true}));
    ASSERT_TRUE(debug.ok());
    ASSERT_EQ(debug.module.functions.size(), 2u);
    EXPECT_EQ(debug.module.functions[1].blocks.size(), module.functions[1].blocks.size());
    ASSERT_FALSE(debug.module.functions[0].blocks[0].instructions.empty());
    EXPECT_GT(debug.module.functions[0].blocks[0].instructions[0].source.begin.line, 0u);
    const auto release = deserialize(serialize(module));
    ASSERT_TRUE(release.ok());
    EXPECT_EQ(release.module.functions[0].blocks[0].instructions[0].source.begin.offset, 0u);
}

TEST(SourceCompiler, DatabaseSourceThroughBinaryAndBothSqlBackends)
{
    Module module;
    ASSERT_TRUE(compile(R"(
database Main {
    table User {
        id : int64 primary auto
        age : int = 0
    }
}
func Adults(minAge : int) : User[] {
    return from User u
        where u.age >= minAge
        order u.age desc
        skip 1
        take 10
        select u
}
func Mutate(id : int64, age : int) {
    transaction {
        insert new User { age: age }
        update User u
        where u.id == id
        set {
            u.age += 1
        }
        delete User u
        where u.id == id
    }
}
)",
                        module));
    auto loaded = deserialize(serialize(module));
    ASSERT_TRUE(loaded.ok());
    ASSERT_EQ(loaded.module.databases.size(), 1u);
    ASSERT_EQ(loaded.module.tables.size(), 1u);
    ASSERT_EQ(loaded.module.dbPlans.size(), 4u);
    for (auto dialect : {SqlDialect::kSQLite, SqlDialect::kMySQL}) {
        SqlGenerator sql(loaded.module, dialect);
        auto schema = sql.compileSchema(DatabaseId{0});
        ASSERT_TRUE(schema.ok());
        EXPECT_FALSE(schema.statements.empty());
        const char *verbs[] = {"SELECT", "INSERT", "UPDATE", "DELETE"};
        for (u32 i = 0; i < 4; ++i) {
            auto command = sql.compile(DbPlanId{i});
            ASSERT_TRUE(command.has_value());
            EXPECT_NE(command->sql.find(verbs[i]), std::string::npos) << command->sql;
            EXPECT_FALSE(command->bindings.empty());
        }
    }
}

TEST(SourceCompiler, CorrelatedSubqueryPreservesOuterColumn)
{
    Module module;
    ASSERT_TRUE(compile(R"(
database Main {
    table User {
        id : int64 primary
    }
    table Purchase {
        userId : int64
    }
}
func Buyers() : User[] {
    return from User u
        where (exists from Purchase p
            where p.userId == u.id
            select p)
        select u
}
)",
                        module));
    ASSERT_EQ(module.dbPlans.size(), 2u);
    auto loaded = deserialize(serialize(module));
    ASSERT_TRUE(loaded.ok());
    for (auto dialect : {SqlDialect::kSQLite, SqlDialect::kMySQL}) {
        auto command = SqlGenerator(loaded.module, dialect).compile(DbPlanId{0});
        ASSERT_TRUE(command.has_value());
        EXPECT_NE(command->sql.find("EXISTS"), std::string::npos);
        EXPECT_NE(command->sql.find("userId"), std::string::npos);
    }
}

TEST(SourceCompiler, LiteralValuesSurviveSerialization)
{
    Module module;
    ASSERT_TRUE(compile(R"(
func Text() : string {
    return "中\n\U0001F600"
}
func Flag() : bool {
    return TrUe
}
func Character() : char {
    return '\u4E2D'
}
)",
                        module));
    auto result = deserialize(serialize(module));
    ASSERT_TRUE(result.ok());
    bool text = false, flag = false, character = false;
    for (const auto &constant : result.module.constants) {
        const auto kind = result.module.types.at(constant.type.value).kind;
        if (kind == TypeKind::kString) {
            ASSERT_TRUE(std::holds_alternative<std::string>(constant.value));
            EXPECT_EQ(std::get<std::string>(constant.value), "中\n😀");
            text = true;
        } else if (kind == TypeKind::kBool) {
            ASSERT_TRUE(std::holds_alternative<bool>(constant.value));
            EXPECT_TRUE(std::get<bool>(constant.value));
            flag = true;
        } else if (kind == TypeKind::kChar) {
            ASSERT_TRUE(std::holds_alternative<u64>(constant.value));
            EXPECT_EQ(std::get<u64>(constant.value), 0x4e2du);
            character = true;
        }
    }
    EXPECT_TRUE(text);
    EXPECT_TRUE(flag);
    EXPECT_TRUE(character);
}

TEST(SourceCompiler, CharacterUnderscoreNullAndSupplementaryScalars)
{
    Module module;
    ASSERT_TRUE(compile(R"(
func Underscore() : char {
    return '_'
}
func NullCharacter() : char {
    return '\0'
}
func Supplementary() : char {
    return '\U0001F600'
}
)",
                        module));
    auto loaded = deserialize(serialize(module));
    ASSERT_TRUE(loaded.ok());
    std::vector<u64> scalars;
    for (const auto &constant : loaded.module.constants) {
        if (loaded.module.types.at(constant.type.value).kind != TypeKind::kChar)
            continue;
        ASSERT_TRUE(std::holds_alternative<u64>(constant.value));
        scalars.push_back(std::get<u64>(constant.value));
    }
    EXPECT_EQ(scalars, (std::vector<u64>{95, 0, 0x1f600}));
}

TEST(SourceCompiler, SqlTextLiteralsPreserveEmbeddedNulBytes)
{
    Module module;
    ASSERT_TRUE(compile(R"(
database Main {
    table User {
        name : string
    }
}

func Matches() : int {
    return count from User u
        where u.name == "中\0O'Reilly"
        select u
}
)", module));
    for (const auto dialect : {SqlDialect::kSQLite, SqlDialect::kMySQL}) {
        const auto sql = SqlGenerator(module, dialect).compile(DbPlanId{0});
        ASSERT_TRUE(sql.has_value());
        EXPECT_EQ(sql->sql.find('\0'), std::string::npos);
        EXPECT_NE(sql->sql.find("X'E4B8AD004F275265696C6C79'"), std::string::npos);
        EXPECT_NE(sql->sql.find(dialect == SqlDialect::kSQLite ? " AS TEXT" : " USING utf8mb4"),
                  std::string::npos);
    }
}

TEST(SourceCompiler, NativeSignaturesAndCallsSurviveBinaryRoundTrip)
{
    Module module;
    ASSERT_TRUE(compile(R"(
extern func Plain(value : int) : int
extern func Log(value : int)
extern namespace Host {
    func Double(value : int) : int
}
func Use(value : int) : int {
    Log(value)
    return Host.Double(Plain(value))
}
)", module));
    auto loaded = deserialize(serialize(module));
    ASSERT_TRUE(loaded.ok());
    ASSERT_EQ(loaded.module.externs.size(), 3u);
    EXPECT_EQ(loaded.module.string(loaded.module.externs[0].qualifiedName), "Plain");
    EXPECT_EQ(loaded.module.string(loaded.module.externs[1].qualifiedName), "Log");
    EXPECT_EQ(loaded.module.string(loaded.module.externs[2].qualifiedName), "Host.Double");
    const auto &function = loaded.module.functions.at(0);
    std::size_t calls = 0;
    for (const auto &block : function.blocks) for (const auto &instruction : block.instructions) {
        if (instruction.opcode != Opcode::kCallExtern) continue;
        ++calls;
        ASSERT_LT(instruction.reference, loaded.module.externs.size());
        if (instruction.reference == 1) EXPECT_FALSE(instruction.result.valid());
        else EXPECT_TRUE(instruction.result.valid());
    }
    EXPECT_EQ(calls, 3u);
}
