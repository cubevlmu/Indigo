#include "indigo/frontend/Frontend.hpp"
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>

using namespace indigo;

static std::string diagnostics(const ParseResult &result)
{
    std::string out;
    for (const auto &d : result.diagnostics)
        out += d.message + "\n";
    return out;
}
static FuncDecl *function(AstModule *module, std::size_t index = 0)
{
    return dynamic_cast<FuncDecl *>(module->declarations.at(index));
}


TEST(AstBuilderRegression, AllSyntaxFixturesReachAst)
{
    for (const auto &entry : std::filesystem::directory_iterator(
             std::filesystem::path(INDIGO_TEST_FIXTURE_DIR) / "valid")) {
        if (entry.path().extension() != ".ind")
            continue;
        SCOPED_TRACE(entry.path().filename().string());
        std::ifstream input(entry.path(), std::ios::binary);
        const std::string source{std::istreambuf_iterator<char>(input), {}};
        AstArena arena;
        auto result = parseSource(source, arena);
        ASSERT_TRUE(result.ok()) << diagnostics(result);
        // The empty fixture is intentional. Every nonempty fixture contains declarations.
        if (!source.empty())
            EXPECT_FALSE(result.module->declarations.empty());
    }
}

TEST(AstBuilderRegression, RejectsSyntaxFixtures)
{
    for (const auto &entry : std::filesystem::directory_iterator(
             std::filesystem::path(INDIGO_TEST_FIXTURE_DIR) / "syntax_invalid")) {
        if (entry.path().extension() != ".ind")
            continue;
        SCOPED_TRACE(entry.path().filename().string());
        std::ifstream input(entry.path(), std::ios::binary);
        const std::string source{std::istreambuf_iterator<char>(input), {}};
        AstArena arena;
        auto result = parseSource(source, arena);
        EXPECT_FALSE(result.ok());
        EXPECT_EQ(result.module, nullptr);
        EXPECT_FALSE(result.diagnostics.empty());
    }
}

TEST(AstBuilderRegression, DeclarationsTypesAndMetadata)
{
    AstArena arena;
    auto result = parseSource(R"(
@name("people")
struct Person {
    @name("nickname")
    names : string?[]? = new string[] {"A", "B"}
}
enum State : string {
    Ready = "ready"
}
@host("log")
extern func log(text : string)
@host("clock")
extern namespace host {
    func now() : datetime
}
@tag("counter")
var counter : int = 1
@tag("limit")
const limit = 10
)",
                                        arena);
    ASSERT_TRUE(result.ok()) << diagnostics(result);
    ASSERT_EQ(result.module->declarations.size(), 6u);
    auto *structure = dynamic_cast<StructDecl *>(result.module->declarations[0]);
    ASSERT_NE(structure, nullptr);
    ASSERT_EQ(structure->attributes.size(), 1u);
    EXPECT_EQ(structure->attributes[0]->name.text, "name");
    ASSERT_EQ(structure->fields.size(), 1u);
    auto *field = structure->fields[0];
    ASSERT_EQ(field->attributes.size(), 1u);
    auto *nullable = dynamic_cast<NullableTypeSyntax *>(field->type);
    ASSERT_NE(nullable, nullptr);
    auto *array = dynamic_cast<ArrayTypeSyntax *>(nullable->inner);
    ASSERT_NE(array, nullptr);
    EXPECT_EQ(array->element->kind, AstKind::kNullableTypeSyntax);
    auto *init = dynamic_cast<NewArrayExpr *>(field->defaultValue);
    ASSERT_NE(init, nullptr);
    EXPECT_EQ(init->initialLength, nullptr);
    EXPECT_EQ(init->elements.size(), 2u);
    auto *enumeration = dynamic_cast<EnumDecl *>(result.module->declarations[1]);
    ASSERT_NE(enumeration, nullptr);
    EXPECT_EQ(enumeration->baseType, EnumBaseType::kString);
    ASSERT_EQ(enumeration->members.size(), 1u);
    EXPECT_EQ(enumeration->members[0]->name.text, "Ready");
    auto *external = dynamic_cast<ExternFuncDecl *>(result.module->declarations[2]);
    ASSERT_NE(external, nullptr);
    ASSERT_EQ(external->parameters.size(), 1u);
    ASSERT_EQ(external->attributes.size(), 1u);
    EXPECT_EQ(external->attributes[0]->name.text, "host");
    EXPECT_EQ(external->returnType, nullptr);
    auto *space = dynamic_cast<ExternNamespaceDecl *>(result.module->declarations[3]);
    ASSERT_NE(space, nullptr);
    ASSERT_EQ(space->functions.size(), 1u);
    ASSERT_EQ(space->attributes.size(), 1u);
    EXPECT_EQ(space->functions[0]->name.text, "now");
    EXPECT_EQ(result.module->declarations[4]->kind, AstKind::kGlobalVarDecl);
    EXPECT_EQ(result.module->declarations[5]->kind, AstKind::kGlobalConstDecl);
    EXPECT_EQ(static_cast<GlobalVarDecl *>(result.module->declarations[4])->attributes.size(),
              1u);
    EXPECT_EQ(
        static_cast<GlobalConstDecl *>(result.module->declarations[5])->attributes.size(), 1u);
}

TEST(AstBuilderRegression, DatabaseConstraintsAndIndexes)
{
    AstArena arena;
    auto result = parseSource(R"(
database Main {
    @name("app")
    schema App {
        table User {
            id : int64 primary auto
            email : string notnull unique
            age : int = 0
            constraints {
                check(age >= 0)
            }
            indexes {
                index(age)
                unique(email)
            }
        }
        table Link {
            userId : int64
            roleId : int64
            constraints {
                primary(userId, roleId)
                foreign(userId) references Main.App.User.id
            }
        }
    }
}
)",
                                        arena);
    ASSERT_TRUE(result.ok()) << diagnostics(result);
    auto *db = dynamic_cast<DatabaseDecl *>(result.module->declarations.at(0));
    ASSERT_NE(db, nullptr);
    auto *schema = dynamic_cast<SchemaDecl *>(db->members.at(0));
    ASSERT_NE(schema, nullptr);
    ASSERT_EQ(schema->attributes.size(), 1u);
    ASSERT_EQ(schema->tables.size(), 2u);
    auto *user = schema->tables[0];
    ASSERT_EQ(user->fields.size(), 3u);
    EXPECT_TRUE(user->fields[0]->primary);
    EXPECT_TRUE(user->fields[0]->autoIncrement);
    EXPECT_TRUE(user->fields[1]->notNull);
    EXPECT_TRUE(user->fields[1]->unique);
    EXPECT_NE(user->fields[2]->defaultValue, nullptr);
    ASSERT_EQ(user->constraints.size(), 1u);
    EXPECT_EQ(user->constraints[0]->kind, AstKind::kCheckConstraint);
    ASSERT_EQ(user->indexes.size(), 2u);
    EXPECT_FALSE(user->indexes[0]->unique);
    EXPECT_TRUE(user->indexes[1]->unique);
    auto *link = schema->tables[1];
    ASSERT_EQ(link->constraints.size(), 2u);
    auto *primary = dynamic_cast<PrimaryConstraint *>(link->constraints[0]);
    ASSERT_NE(primary, nullptr);
    EXPECT_EQ(primary->fields.size(), 2u);
    auto *foreign = dynamic_cast<ForeignConstraint *>(link->constraints[1]);
    ASSERT_NE(foreign, nullptr);
    EXPECT_EQ(foreign->referencedTable.parts.size(), 3u);
    EXPECT_EQ(foreign->referencedField.text, "id");
}

TEST(AstBuilderRegression, PrecedenceAssociativityAndPostfix)
{
    AstArena arena;
    auto result = parseSource(R"(
func f() {
    var x = 10 - 3 - 2 * 4
    a = b = 5
    rows[1].value += factory(2).items[0]++
    var ok = !a && b || c
}
)",
                                        arena);
    ASSERT_TRUE(result.ok()) << diagnostics(result);
    auto *body = function(result.module)->body;
    ASSERT_EQ(body->statements.size(), 4u);
    auto *variable = dynamic_cast<VarDeclStmt *>(body->statements[0]);
    ASSERT_NE(variable, nullptr);
    auto *subtract = dynamic_cast<BinaryExpr *>(variable->declaration.initializer);
    ASSERT_NE(subtract, nullptr);
    EXPECT_EQ(subtract->op, BinaryOp::kSubtract);
    ASSERT_EQ(subtract->left->kind, AstKind::kBinaryExpr);
    EXPECT_EQ(static_cast<BinaryExpr *>(subtract->left)->op, BinaryOp::kSubtract);
    ASSERT_EQ(subtract->right->kind, AstKind::kBinaryExpr);
    EXPECT_EQ(static_cast<BinaryExpr *>(subtract->right)->op, BinaryOp::kMultiply);
    auto *assignment = dynamic_cast<AssignmentExpr *>(
        static_cast<ExprStmt *>(body->statements[1])->expression);
    ASSERT_NE(assignment, nullptr);
    EXPECT_EQ(assignment->value->kind, AstKind::kAssignmentExpr);
    assignment = dynamic_cast<AssignmentExpr *>(
        static_cast<ExprStmt *>(body->statements[2])->expression);
    ASSERT_NE(assignment, nullptr);
    EXPECT_EQ(assignment->op, AssignmentOp::kAddAssign);
    auto *member = dynamic_cast<MemberExpr *>(assignment->target);
    ASSERT_NE(member, nullptr);
    EXPECT_EQ(member->object->kind, AstKind::kIndexExpr);
    auto *postfix = dynamic_cast<UnaryExpr *>(assignment->value);
    ASSERT_NE(postfix, nullptr);
    EXPECT_EQ(postfix->position, UnaryPosition::kPostfix);
    auto *index = dynamic_cast<IndexExpr *>(postfix->operand);
    ASSERT_NE(index, nullptr);
    member = dynamic_cast<MemberExpr *>(index->object);
    ASSERT_NE(member, nullptr);
    EXPECT_EQ(member->object->kind, AstKind::kCallExpr);
    variable = static_cast<VarDeclStmt *>(body->statements[3]);
    auto *logical = dynamic_cast<BinaryExpr *>(variable->declaration.initializer);
    ASSERT_NE(logical, nullptr);
    EXPECT_EQ(logical->op, BinaryOp::kLogicalOr);
    EXPECT_EQ(static_cast<BinaryExpr *>(logical->left)->op, BinaryOp::kLogicalAnd);
}

TEST(AstBuilderRegression, OptionalForClausesAndControlFlow)
{
    AstArena arena;
    auto result = parseSource(R"(
func f() {
    for ;; i++ {
        continue
    }
    for ; i < 3; {
        break
    }
    for var j = 0; j < 2; j++ {
    }
    while true {
        if a {
            return
        } else if b {
            throw "error"
        } else {
            transaction {
                rollback
            }
        }
    }
}
)",
                                        arena);
    ASSERT_TRUE(result.ok()) << diagnostics(result);
    const auto &statements = function(result.module)->body->statements;
    ASSERT_EQ(statements.size(), 4u);
    auto *loop = dynamic_cast<ForStmt *>(statements[0]);
    ASSERT_NE(loop, nullptr);
    EXPECT_EQ(loop->initializer, nullptr);
    EXPECT_EQ(loop->condition, nullptr);
    ASSERT_NE(loop->iteration, nullptr);
    EXPECT_EQ(loop->body->statements.at(0)->kind, AstKind::kContinueStmt);
    loop = dynamic_cast<ForStmt *>(statements[1]);
    ASSERT_NE(loop, nullptr);
    EXPECT_NE(loop->condition, nullptr);
    EXPECT_EQ(loop->iteration, nullptr);
    EXPECT_EQ(loop->body->statements.at(0)->kind, AstKind::kBreakStmt);
    loop = dynamic_cast<ForStmt *>(statements[2]);
    ASSERT_NE(loop, nullptr);
    ASSERT_NE(loop->initializer, nullptr);
    EXPECT_EQ(loop->initializer->kind, AstKind::kVarDeclStmt);
    auto *whileLoop = dynamic_cast<WhileStmt *>(statements[3]);
    ASSERT_NE(whileLoop, nullptr);
    auto *condition = dynamic_cast<IfStmt *>(whileLoop->body->statements.at(0));
    ASSERT_NE(condition, nullptr);
    EXPECT_EQ(condition->branches.size(), 2u);
    ASSERT_NE(condition->elseBody, nullptr);
    EXPECT_EQ(condition->elseBody->statements.at(0)->kind, AstKind::kTransactionStmt);
}

TEST(AstBuilderRegression, QueryClausesAndCrud)
{
    AstArena arena;
    auto result = parseSource(R"(
func f() {
    var q = from Order o
        left join User u on o.userId == u.id
        where o.id > 0
        group by u.id
        having count(o.id) > 1
        order u.id desc, count(o.id) asc
        skip 2
        take 10
        select distinct {
            id: u.id
            total: count(o.id)
        }
    insert new User { id: 1 }
    update User u
    where u.id == 1
    set {
        u.id += 2
    }
    delete User u
    where u.id == 3
}
)",
                                        arena);
    ASSERT_TRUE(result.ok()) << diagnostics(result);
    const auto &statements = function(result.module)->body->statements;
    ASSERT_EQ(statements.size(), 4u);
    auto *q = dynamic_cast<QueryExpr *>(
        static_cast<VarDeclStmt *>(statements[0])->declaration.initializer);
    ASSERT_NE(q, nullptr);
    EXPECT_EQ(q->from.source.parts.at(0).text, "Order");
    ASSERT_EQ(q->joins.size(), 1u);
    EXPECT_EQ(q->joins[0].kind, JoinKind::kLeft);
    EXPECT_NE(q->joins[0].condition, nullptr);
    EXPECT_NE(q->where, nullptr);
    EXPECT_EQ(q->groupBy.size(), 1u);
    EXPECT_NE(q->having, nullptr);
    ASSERT_EQ(q->orderBy.size(), 2u);
    EXPECT_EQ(q->orderBy[0].direction, OrderDirection::kDescending);
    EXPECT_NE(q->skip, nullptr);
    EXPECT_NE(q->take, nullptr);
    EXPECT_TRUE(q->distinct);
    auto *projection = dynamic_cast<AnonymousObjectExpr *>(q->projection);
    ASSERT_NE(projection, nullptr);
    EXPECT_EQ(projection->fields.size(), 2u);
    EXPECT_EQ(statements[1]->kind, AstKind::kInsertStmt);
    auto *update = dynamic_cast<UpdateStmt *>(statements[2]);
    ASSERT_NE(update, nullptr);
    EXPECT_NE(update->where, nullptr);
    ASSERT_EQ(update->assignments.size(), 1u);
    EXPECT_EQ(update->assignments[0].op, AssignmentOp::kAddAssign);
    auto *deletion = dynamic_cast<DeleteStmt *>(statements[3]);
    ASSERT_NE(deletion, nullptr);
    EXPECT_NE(deletion->where, nullptr);
}

TEST(AstBuilderRegression, UnicodeEscapesAndSourcePositions)
{
    AstArena arena;
    const std::string source =
        "const S = \"中\\n\\r\\t\\\\\\\"\\'\\0\\x41\\u4E2D\\U0001F600\"\r\nconst C = '中'\rconst B "
        "= TrUe\n";
    auto result = parseSource(source, arena);
    ASSERT_TRUE(result.ok()) << diagnostics(result);
    ASSERT_EQ(result.module->declarations.size(), 3u);
    auto *str = dynamic_cast<StringLiteralExpr *>(
        static_cast<GlobalConstDecl *>(result.module->declarations[0])
            ->declaration.initializer);
    ASSERT_NE(str, nullptr);
    std::string expected = "中\n\r\t\\\"'";
    expected.push_back('\0');
    expected += "A中😀";
    EXPECT_EQ(std::string(str->value), expected);
    EXPECT_EQ(str->span.begin.offset, source.find('"'));
    EXPECT_EQ(str->span.end.offset, source.find("\r\n"));
    auto *character = static_cast<GlobalConstDecl *>(result.module->declarations[1]);
    EXPECT_EQ(character->span.begin.line, 2u);
    EXPECT_EQ(character->declaration.name.span.begin.offset, source.find("C ="));
    auto *boolean = static_cast<GlobalConstDecl *>(result.module->declarations[2]);
    EXPECT_EQ(boolean->span.begin.line, 3u);
    EXPECT_EQ(static_cast<LiteralExpr *>(boolean->declaration.initializer)->raw, "true");
    EXPECT_EQ(result.module->span.end.offset, source.size());
}

TEST(AstBuilderRegression, ModuleImportsQueryModesAndCase)
{
    AstArena arena;
    const std::string source = R"(MoDuLe App.Models
import "lib\u002Fusers.ind"
FuNc Find() : InT {
    var all = from User u select u
    var firstRow = FIRST from User u select u
    var one = single from User u select u
    var total = count from User u select u
    var any = exists from User u select u
    return 0
}
)";
    auto result = parseSource(source, arena);
    ASSERT_TRUE(result.ok()) << diagnostics(result);
    ASSERT_EQ(result.module->name.parts.size(), 2u);
    EXPECT_EQ(result.module->name.parts[0].text, "App");
    EXPECT_EQ(result.module->name.parts[1].text, "Models");
    ASSERT_EQ(result.module->imports.size(), 1u);
    EXPECT_EQ(result.module->imports[0]->path, "lib/users.ind");
    auto *func = function(result.module);
    ASSERT_NE(func, nullptr);
    EXPECT_EQ(func->name.text, "Find");
    auto *type = dynamic_cast<NamedTypeSyntax *>(func->returnType);
    ASSERT_NE(type, nullptr);
    ASSERT_EQ(type->name.parts.size(), 1u);
    EXPECT_EQ(type->name.parts[0].text, "int");
    EXPECT_EQ(type->name.parts[0].span.begin.offset, source.find("InT"));
    const QueryResultMode modes[] = {
        QueryResultMode::kMany, QueryResultMode::kFirst, QueryResultMode::kSingle,
        QueryResultMode::kCount, QueryResultMode::kExists};
    ASSERT_EQ(func->body->statements.size(), 6u);
    for (std::size_t i = 0; i < 5; ++i) {
        auto *var = dynamic_cast<VarDeclStmt *>(func->body->statements[i]);
        ASSERT_NE(var, nullptr);
        auto *query = dynamic_cast<QueryExpr *>(var->declaration.initializer);
        ASSERT_NE(query, nullptr);
        EXPECT_EQ(query->mode, modes[i]);
        EXPECT_EQ(query->from.source.parts[0].text, "User");
    }
}

TEST(AstBuilderRegression, InvalidEscapesAreDiagnostics)
{
    for (const auto literal :
         {"\"\\uD800\"", "\"\\U00110000\"", "'\\uDFFF'", "'ab'", "\"\\N\"", "\"\\xG1\""}) {
        SCOPED_TRACE(literal);
        AstArena arena;
        auto result = parseSource(std::string("const X = ") + literal + "\n", arena);
        EXPECT_FALSE(result.ok());
        EXPECT_EQ(result.module, nullptr);
        EXPECT_FALSE(result.diagnostics.empty());
    }
}

TEST(AstBuilderRegression, InvalidUtf8AndRawNulAreDiagnostics)
{
    for (const auto bytes : {std::string("\xc0\x80", 2), std::string("\xed\xa0\x80", 3),
                             std::string("\xf4\x90\x80\x80", 4), std::string("\xe4\xb8", 2),
                             std::string("\x80", 1), std::string(1, '\0')}) {
        AstArena arena;
        const auto source = std::string("// ") + bytes + "\n";
        auto result = parseSource(source, arena);
        EXPECT_FALSE(result.ok());
        ASSERT_FALSE(result.diagnostics.empty());
        EXPECT_EQ(result.diagnostics[0].span.begin.offset, 3u);
        EXPECT_EQ(result.diagnostics[0].span.begin.column, 4u);
    }
}

TEST(AstBuilderRegression, SyntaxDiagnosticUsesByteOffsetsAfterUnicode)
{
    AstArena arena;
    const std::string source = "const S = \"中\"\r?\n";
    auto result = parseSource(source, arena);
    ASSERT_FALSE(result.ok());
    ASSERT_FALSE(result.diagnostics.empty());
    EXPECT_EQ(result.diagnostics[0].span.begin.offset, source.find('?'));
    EXPECT_EQ(result.diagnostics[0].span.begin.line, 2u);
    EXPECT_EQ(result.diagnostics[0].span.begin.column, 1u);
}
