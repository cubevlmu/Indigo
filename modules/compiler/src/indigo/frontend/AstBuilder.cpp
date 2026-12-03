/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/frontend/AstBuilder.hpp"
#include "indigo/frontend/SourceText.hpp"

namespace indigo {

    static std::string lower(std::string text)
    {
        for (auto& c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    }

    static AssignmentOp assignmentOp(std::size_t token)
    {
        switch (token) {
        case IndigoParser::EQUAL:
            return AssignmentOp::kAssign;
        case IndigoParser::PLUS_EQUAL:
            return AssignmentOp::kAddAssign;
        case IndigoParser::MINUS_EQUAL:
            return AssignmentOp::kSubtractAssign;
        case IndigoParser::STAR_EQUAL:
            return AssignmentOp::kMultiplyAssign;
        case IndigoParser::SLASH_EQUAL:
            return AssignmentOp::kDivideAssign;
        default:
            throw SourceError("unsupported assignment operator");
        }
    }
    static BinaryOp binaryOp(std::size_t token)
    {
        switch (token) {
        case IndigoParser::PLUS:
            return BinaryOp::kAdd;
        case IndigoParser::MINUS:
            return BinaryOp::kSubtract;
        case IndigoParser::STAR:
            return BinaryOp::kMultiply;
        case IndigoParser::SLASH:
            return BinaryOp::kDivide;
        case IndigoParser::PERCENT:
            return BinaryOp::kModulo;
        case IndigoParser::EQUAL_EQUAL:
            return BinaryOp::kEqual;
        case IndigoParser::BANG_EQUAL:
            return BinaryOp::kNotEqual;
        case IndigoParser::LESS:
            return BinaryOp::kLess;
        case IndigoParser::LESS_EQUAL:
            return BinaryOp::kLessEqual;
        case IndigoParser::GREATER:
            return BinaryOp::kGreater;
        case IndigoParser::GREATER_EQUAL:
            return BinaryOp::kGreaterEqual;
        case IndigoParser::AND_AND:
            return BinaryOp::kLogicalAnd;
        case IndigoParser::OR_OR:
            return BinaryOp::kLogicalOr;
        default:
            throw SourceError("unsupported binary operator");
        }
    }
    static UnaryOp unaryOp(std::size_t token)
    {
        switch (token) {
        case IndigoParser::PLUS:
            return UnaryOp::kPositive;
        case IndigoParser::MINUS:
            return UnaryOp::kNegative;
        case IndigoParser::BANG:
            return UnaryOp::kLogicalNot;
        case IndigoParser::PLUS_PLUS:
            return UnaryOp::kIncrement;
        case IndigoParser::MINUS_MINUS:
            return UnaryOp::kDecrement;
        default:
            throw SourceError("unsupported unary operator");
        }
    }


    AstBuilder::AstBuilder(AstArena& arena, std::string_view source) : m_arena(arena)
    {
        SourcePosition position;
        bool previousCR = false;
        for (std::size_t offset = 0; offset < source.size();) {
            position.offset = static_cast<u32>(offset);
            m_positions.push_back(position);
            const auto scalar = nextScalar(source, offset);
            if (scalar == '\r' || (scalar == '\n' && !previousCR)) {
                ++position.line;
                position.column = 1;
            }
            else if (scalar != '\n')
                ++position.column;
            previousCR = scalar == '\r';
            position.offset = static_cast<u32>(offset);
        }
        m_positions.push_back(position);
    }
    AstModule* AstBuilder::build(IndigoParser::CompilationUnitContext* root)
    {
        return std::any_cast<AstModule*>(visitCompilationUnit(root));
    }
    SourceSpan AstBuilder::tokenSpan(const antlr4::Token* token) const
    {
        if (!token)
            return {};
        const auto begin = token->getStartIndex();
        const auto end = token->getType() == antlr4::Token::EOF ? begin : token->getStopIndex() + 1;
        if (begin < m_positions.size() && end < m_positions.size())
            return { m_positions[begin], m_positions[end] };
        SourceSpan out;
        out.begin = { static_cast<u32>(begin), static_cast<u32>(token->getLine()),
                     static_cast<u32>(token->getCharPositionInLine() + 1) };
        out.end = out.begin;
        out.end.offset = static_cast<u32>(end);
        out.end.column += static_cast<u32>(token->getText().size());
        return out;
    }
    SourceSpan AstBuilder::span(const antlr4::ParserRuleContext* ctx) const
    {
        if (!ctx)
            return {};
        auto out = tokenSpan(ctx->getStart());
        out.end = tokenSpan(ctx->getStop()).end;
        return out;
    }
    Identifier AstBuilder::identifier(const antlr4::Token* token) const
    {
        Identifier out(token->getText(), m_arena.resource());
        out.span = tokenSpan(token);
        return out;
    }
    QualifiedName AstBuilder::qualifiedName(IndigoParser::QualifiedNameContext* ctx) const
    {
        QualifiedName out(m_arena.resource());
        for (auto* part : ctx->nameSegment())
            out.parts.push_back(identifier(part->getStart()));
        return out;
    }
    std::string AstBuilder::decodeStringLiteral(std::string_view raw) const
    {
        return decodeQuotedLiteral(raw);
    }
    u32 AstBuilder::decodeCharLiteral(std::string_view raw) const
    {
        return characterScalar(raw);
    }

    TypeSyntax* AstBuilder::type(IndigoParser::TypeRefContext* ctx)
    {
        if (!ctx)
            return nullptr;
        auto* base = ctx->primaryType();
        QualifiedName name(m_arena.resource());
        if (base->qualifiedName())
            name = qualifiedName(base->qualifiedName());
        else {
            auto part = identifier(base->getStart());
            part.text = lower(base->getText());
            name.parts.push_back(std::move(part));
        }
        TypeSyntax* out = m_arena.make<NamedTypeSyntax>(std::move(name), span(base));
        for (auto* suffix : ctx->typeSuffix()) {
            SourceSpan location{ out->span.begin, span(suffix).end };
            if (suffix->QUESTION())
                out = m_arena.make<NullableTypeSyntax>(out, location);
            else
                out = m_arena.make<ArrayTypeSyntax>(out, location);
        }
        return out;
    }
    void AstBuilder::attributes(IndigoParser::AttributesContext* ctx,
        std::pmr::vector<Attribute*>& out)
    {
        if (!ctx)
            return;
        for (auto* syntax : ctx->attribute()) {
            auto* item = m_arena.make<Attribute>(identifier(syntax->IDENTIFIER()->getSymbol()),
                m_arena.resource(), span(syntax));
            if (syntax->argumentList())
                for (auto* arg : syntax->argumentList()->expression())
                    item->arguments.push_back(expression(arg));
            out.push_back(item);
        }
    }
    void AstBuilder::decorate(Decl* decl, IndigoParser::AttributesContext* ctx)
    {
        if (!ctx)
            return;
        switch (decl->kind) {
        case AstKind::kDatabaseDecl:
            attributes(ctx, static_cast<DatabaseDecl*>(decl)->attributes);
            break;
        case AstKind::kSchemaDecl:
            attributes(ctx, static_cast<SchemaDecl*>(decl)->attributes);
            break;
        case AstKind::kTableDecl:
            attributes(ctx, static_cast<TableDecl*>(decl)->attributes);
            break;
        case AstKind::kStructDecl:
            attributes(ctx, static_cast<StructDecl*>(decl)->attributes);
            break;
        case AstKind::kEnumDecl:
            attributes(ctx, static_cast<EnumDecl*>(decl)->attributes);
            break;
        case AstKind::kFuncDecl:
            attributes(ctx, static_cast<FuncDecl*>(decl)->attributes);
            break;
        case AstKind::kExternFuncDecl:
            attributes(ctx, static_cast<ExternFuncDecl*>(decl)->attributes);
            break;
        case AstKind::kExternNamespaceDecl:
            attributes(ctx, static_cast<ExternNamespaceDecl*>(decl)->attributes);
            break;
        case AstKind::kGlobalVarDecl:
            attributes(ctx, static_cast<GlobalVarDecl*>(decl)->attributes);
            break;
        case AstKind::kGlobalConstDecl:
            attributes(ctx, static_cast<GlobalConstDecl*>(decl)->attributes);
            break;
        default:
            throw SourceError("attributes are not supported on this declaration", span(ctx));
        }
    }
    VarDeclData AstBuilder::variable(IndigoParser::VarDeclContext* ctx)
    {
        VarDeclData out(identifier(ctx->IDENTIFIER()->getSymbol()));
        out.type = type(ctx->typeRef());
        out.initializer = expression(ctx->expression());
        return out;
    }
    ConstDeclData AstBuilder::constant(IndigoParser::ConstDeclContext* ctx)
    {
        ConstDeclData out(identifier(ctx->IDENTIFIER()->getSymbol()));
        out.type = type(ctx->typeRef());
        out.initializer = expression(ctx->expression());
        return out;
    }
    Decl* AstBuilder::declaration(IndigoParser::TopLevelDeclContext* ctx)
    {
        Decl* out = nullptr;
        if (ctx->databaseDecl())
            out = std::any_cast<DatabaseDecl*>(visitDatabaseDecl(ctx->databaseDecl()));
        else if (ctx->structDecl())
            out = std::any_cast<StructDecl*>(visitStructDecl(ctx->structDecl()));
        else if (ctx->enumDecl())
            out = std::any_cast<EnumDecl*>(visitEnumDecl(ctx->enumDecl()));
        else if (ctx->externDecl())
            out = std::any_cast<Decl*>(visitExternDecl(ctx->externDecl()));
        else if (ctx->functionDecl())
            out = std::any_cast<FuncDecl*>(visitFunctionDecl(ctx->functionDecl()));
        else if (auto* global = ctx->globalVarDecl())
            out = m_arena.make<GlobalVarDecl>(variable(global->varDecl()), span(global));
        else if (auto* global = ctx->globalConstDecl())
            out = m_arena.make<GlobalConstDecl>(constant(global->constDecl()), span(global));
        if (!out)
            throw SourceError("unsupported declaration", span(ctx));
        decorate(out, ctx->attributes());
        return out;
    }
    std::any AstBuilder::visitCompilationUnit(IndigoParser::CompilationUnitContext* ctx)
    {
        auto* out = m_arena.make<AstModule>(m_arena.resource(), span(ctx));
        if (ctx->moduleDecl())
            out->name = qualifiedName(ctx->moduleDecl()->qualifiedName());
        for (auto* item : ctx->importDecl()) {
            try {
                out->imports.push_back(m_arena.make<ImportDecl>(
                    decodeStringLiteral(item->STRING_LITERAL()->getText()), m_arena.resource(),
                    span(item)));
            }
            catch (const SourceError& error) {
                throw SourceError(error.what(), span(item));
            }
        }
        for (auto* item : ctx->topLevelDecl())
            out->declarations.push_back(declaration(item));
        return out;
    }
    std::any AstBuilder::visitDatabaseDecl(IndigoParser::DatabaseDeclContext* ctx)
    {
        auto* out = m_arena.make<DatabaseDecl>(identifier(ctx->IDENTIFIER()->getSymbol()),
            m_arena.resource(), span(ctx));
        for (auto* item : ctx->databaseMember()) {
            Decl* member;
            if (item->schemaDecl())
                member = std::any_cast<SchemaDecl*>(visitSchemaDecl(item->schemaDecl()));
            else
                member = std::any_cast<TableDecl*>(visitTableDecl(item->tableDecl()));
            decorate(member, item->attributes());
            out->members.push_back(member);
        }
        return out;
    }
    std::any AstBuilder::visitSchemaDecl(IndigoParser::SchemaDeclContext* ctx)
    {
        auto* out = m_arena.make<SchemaDecl>(identifier(ctx->IDENTIFIER()->getSymbol()),
            m_arena.resource(), span(ctx));
        for (auto* item : ctx->schemaMember()) {
            auto* table = std::any_cast<TableDecl*>(visitTableDecl(item->tableDecl()));
            decorate(table, item->attributes());
            out->tables.push_back(table);
        }
        return out;
    }
    std::any AstBuilder::visitTableDecl(IndigoParser::TableDeclContext* ctx)
    {
        auto* out = m_arena.make<TableDecl>(identifier(ctx->IDENTIFIER()->getSymbol()),
            m_arena.resource(), span(ctx));
        for (auto* member : ctx->tableMember()) {
            if (auto* item = member->tableFieldDecl()) {
                auto* field = m_arena.make<FieldDecl>(identifier(item->IDENTIFIER()->getSymbol()),
                    m_arena.resource(), span(item));
                field->type = type(item->typeRef());
                field->defaultValue = expression(item->expression());
                attributes(item->attributes(), field->attributes);
                for (auto* modifier : item->inlineFieldModifier()) {
                    if (modifier->PRIMARY())
                        field->primary = true;
                    if (modifier->AUTO())
                        field->autoIncrement = true;
                    if (modifier->NOTNULL())
                        field->notNull = true;
                    if (modifier->UNIQUE())
                        field->unique = true;
                }
                out->fields.push_back(field);
            }
            else if (auto* constraints = member->constraintsBlock()) {
                for (auto* item : constraints->constraintDecl()) {
                    if (auto* key = item->primaryConstraint()) {
                        auto* node =
                            m_arena.make<PrimaryConstraint>(m_arena.resource(), span(key));
                        for (auto* id : key->identifierList()->IDENTIFIER())
                            node->fields.push_back(identifier(id->getSymbol()));
                        out->constraints.push_back(node);
                    }
                    else if (auto* key = item->foreignConstraint()) {
                        auto* node = m_arena.make<ForeignConstraint>(
                            qualifiedName(key->qualifiedName()),
                            identifier(key->IDENTIFIER()->getSymbol()), m_arena.resource(), span(key));
                        for (auto* id : key->identifierList()->IDENTIFIER())
                            node->fields.push_back(identifier(id->getSymbol()));
                        out->constraints.push_back(node);
                    }
                    else {
                        auto* check = item->checkConstraint();
                        out->constraints.push_back(m_arena.make<CheckConstraint>(
                            expression(check->expression()), span(check)));
                    }
                }
            }
            else if (auto* indexes = member->indexesBlock()) {
                for (auto* item : indexes->indexDecl()) {
                    auto* node = m_arena.make<IndexDecl>(m_arena.resource(), span(item));
                    node->unique = item->UNIQUE() != nullptr;
                    for (auto* id : item->identifierList()->IDENTIFIER())
                        node->fields.push_back(identifier(id->getSymbol()));
                    out->indexes.push_back(node);
                }
            }
        }
        return out;
    }
    std::any AstBuilder::visitStructDecl(IndigoParser::StructDeclContext* ctx)
    {
        auto* out = m_arena.make<StructDecl>(identifier(ctx->IDENTIFIER()->getSymbol()),
            m_arena.resource(), span(ctx));
        for (auto* item : ctx->structFieldDecl()) {
            auto* field = m_arena.make<FieldDecl>(identifier(item->IDENTIFIER()->getSymbol()),
                m_arena.resource(), span(item));
            field->type = type(item->typeRef());
            field->defaultValue = expression(item->expression());
            attributes(item->attributes(), field->attributes);
            out->fields.push_back(field);
        }
        return out;
    }
    std::any AstBuilder::visitEnumDecl(IndigoParser::EnumDeclContext* ctx)
    {
        auto* out = m_arena.make<EnumDecl>(identifier(ctx->IDENTIFIER()->getSymbol()),
            m_arena.resource(), span(ctx));
        if (ctx->enumBaseType() && ctx->enumBaseType()->STRING())
            out->baseType = EnumBaseType::kString;
        for (auto* item : ctx->enumMemberDecl()) {
            auto* member = m_arena.make<EnumMemberDecl>(
                identifier(item->IDENTIFIER()->getSymbol()), span(item));
            member->value = expression(item->expression());
            out->members.push_back(member);
        }
        return out;
    }
    std::any AstBuilder::visitFunctionDecl(IndigoParser::FunctionDeclContext* ctx)
    {
        auto* signature = ctx->functionSignature();
        auto* out = m_arena.make<FuncDecl>(identifier(signature->IDENTIFIER()->getSymbol()),
            m_arena.resource(), span(ctx));
        out->returnType = type(signature->typeRef());
        if (signature->parameterList())
            for (auto* param : signature->parameterList()->parameter())
                out->parameters.emplace_back(identifier(param->IDENTIFIER()->getSymbol()),
                    type(param->typeRef()));
        out->body = block(ctx->block());
        return out;
    }
    ExternFuncDecl* AstBuilder::externFunction(IndigoParser::FunctionSignatureContext* ctx)
    {
        auto* out = m_arena.make<ExternFuncDecl>(identifier(ctx->IDENTIFIER()->getSymbol()),
            m_arena.resource(), span(ctx));
        out->returnType = type(ctx->typeRef());
        if (ctx->parameterList())
            for (auto* param : ctx->parameterList()->parameter())
                out->parameters.emplace_back(identifier(param->IDENTIFIER()->getSymbol()),
                    type(param->typeRef()));
        return out;
    }
    std::any AstBuilder::visitExternDecl(IndigoParser::ExternDeclContext* ctx)
    {
        if (ctx->functionSignature()) {
            auto* out = externFunction(ctx->functionSignature());
            out->span = span(ctx);
            return static_cast<Decl*>(out);
        }
        auto* out = m_arena.make<ExternNamespaceDecl>(identifier(ctx->IDENTIFIER()->getSymbol()),
            m_arena.resource(), span(ctx));
        for (auto* item : ctx->externNamespaceFunction())
            out->functions.push_back(externFunction(item->functionSignature()));
        return static_cast<Decl*>(out);
    }

    BlockStmt* AstBuilder::block(IndigoParser::BlockContext* ctx)
    {
        auto* out = m_arena.make<BlockStmt>(m_arena.resource(), span(ctx));
        for (auto* item : ctx->statement())
            if (auto* node = statement(item))
                out->statements.push_back(node);
        return out;
    }
    Stmt* AstBuilder::statement(IndigoParser::StatementContext* ctx)
    {
        if (ctx->varDecl())
            return m_arena.make<VarDeclStmt>(variable(ctx->varDecl()), span(ctx));
        if (ctx->constDecl())
            return m_arena.make<ConstDeclStmt>(constant(ctx->constDecl()), span(ctx));
        if (ctx->ifStmt())
            return std::any_cast<IfStmt*>(visitIfStmt(ctx->ifStmt()));
        if (ctx->forStmt())
            return std::any_cast<ForStmt*>(visitForStmt(ctx->forStmt()));
        if (ctx->whileStmt())
            return std::any_cast<WhileStmt*>(visitWhileStmt(ctx->whileStmt()));
        if (ctx->transactionStmt())
            return std::any_cast<TransactionStmt*>(visitTransactionStmt(ctx->transactionStmt()));
        if (ctx->BREAK())
            return m_arena.make<BreakStmt>(span(ctx));
        if (ctx->CONTINUE())
            return m_arena.make<ContinueStmt>(span(ctx));
        if (ctx->ROLLBACK())
            return m_arena.make<RollbackStmt>(span(ctx));
        if (auto* item = ctx->returnStmt())
            return m_arena.make<ReturnStmt>(expression(item->expression()), span(item));
        if (auto* item = ctx->throwStmt())
            return m_arena.make<ThrowStmt>(expression(item->expression()), span(item));
        if (auto* item = ctx->insertStmt())
            return m_arena.make<InsertStmt>(expression(item->expression()), span(item));
        if (auto* item = ctx->updateStmt()) {
            auto* out = m_arena.make<UpdateStmt>(qualifiedName(item->qualifiedName()),
                identifier(item->IDENTIFIER()->getSymbol()),
                m_arena.resource(), span(item));
            out->where = expression(item->expression());
            for (auto* assignment : item->updateAssignment())
                out->assignments.push_back(
                    { assignable(assignment->assignableExpression()),
                     assignmentOp(assignment->assignmentOperator()->getStart()->getType()),
                     expression(assignment->expression()) });
            return out;
        }
        if (auto* item = ctx->deleteStmt()) {
            auto* out =
                m_arena.make<DeleteStmt>(qualifiedName(item->qualifiedName()),
                    identifier(item->IDENTIFIER()->getSymbol()), span(item));
            out->where = expression(item->expression());
            return out;
        }
        if (ctx->expression())
            return m_arena.make<ExprStmt>(expression(ctx->expression()), span(ctx));
        if (ctx->NEWLINE())
            return nullptr;
        throw SourceError("unsupported statement", span(ctx));
    }
    std::any AstBuilder::visitIfStmt(IndigoParser::IfStmtContext* ctx)
    {
        auto* out = m_arena.make<IfStmt>(m_arena.resource(), span(ctx));
        const auto conditions = ctx->expression();
        const auto blocks = ctx->block();
        for (std::size_t i = 0; i < conditions.size(); ++i)
            out->branches.push_back({ expression(conditions[i]), block(blocks[i]) });
        if (blocks.size() > conditions.size())
            out->elseBody = block(blocks.back());
        return out;
    }
    std::any AstBuilder::visitForStmt(IndigoParser::ForStmtContext* ctx)
    {
        auto* out = m_arena.make<ForStmt>(span(ctx));
        if (auto* init = ctx->forInit()) {
            if (init->varDecl())
                out->initializer =
                m_arena.make<VarDeclStmt>(variable(init->varDecl()), span(init));
            else
                out->initializer =
                m_arena.make<ExprStmt>(expression(init->expression()), span(init));
        }
        // Absent clauses disappear from the expression vector. Token positions
        // distinguish `for ; condition;` from `for ;; iteration`.
        const auto secondSemicolon = ctx->SEMICOLON(1)->getSymbol()->getTokenIndex();
        for (auto* item : ctx->expression()) {
            if (item->getStart()->getTokenIndex() < secondSemicolon)
                out->condition = expression(item);
            else
                out->iteration = expression(item);
        }
        out->body = block(ctx->block());
        return out;
    }
    std::any AstBuilder::visitWhileStmt(IndigoParser::WhileStmtContext* ctx)
    {
        return m_arena.make<WhileStmt>(expression(ctx->expression()), block(ctx->block()),
            span(ctx));
    }
    std::any AstBuilder::visitTransactionStmt(IndigoParser::TransactionStmtContext* ctx)
    {
        return m_arena.make<TransactionStmt>(block(ctx->block()), span(ctx));
    }
    void AstBuilder::fields(const std::vector<IndigoParser::ObjectInitializerEntryContext*>& entries,
        std::pmr::vector<NamedExpr>& out)
    {
        for (auto* entry : entries)
            out.emplace_back(identifier(entry->IDENTIFIER()->getSymbol()),
                expression(entry->expression()));
    }
    Expr* AstBuilder::assignable(IndigoParser::AssignableExpressionContext* ctx)
    {
        Expr* out = m_arena.make<IdentifierExpr>(identifier(ctx->IDENTIFIER(0)->getSymbol()),
            tokenSpan(ctx->getStart()));
        for (std::size_t i = 1; i < ctx->children.size();) {
            auto* terminal = dynamic_cast<antlr4::tree::TerminalNode*>(ctx->children[i]);
            if (terminal->getSymbol()->getType() == IndigoParser::DOT) {
                auto* name = dynamic_cast<antlr4::tree::TerminalNode*>(ctx->children[i + 1]);
                out = m_arena.make<MemberExpr>(
                    out, identifier(name->getSymbol()),
                    SourceSpan{ out->span.begin, tokenSpan(name->getSymbol()).end });
                i += 2;
            }
            else {
                auto* index = dynamic_cast<IndigoParser::ExpressionContext*>(ctx->children[i + 1]);
                auto* end = dynamic_cast<antlr4::tree::TerminalNode*>(ctx->children[i + 2]);
                out = m_arena.make<IndexExpr>(
                    out, expression(index),
                    SourceSpan{ out->span.begin, tokenSpan(end->getSymbol()).end });
                i += 3;
            }
        }
        return out;
    }
    Expr* AstBuilder::expression(antlr4::ParserRuleContext* ctx)
    {
        if (!ctx)
            return nullptr;
        if (auto* item = dynamic_cast<IndigoParser::ExpressionContext*>(ctx))
            return expression(item->assignmentExpression());
        if (auto* item = dynamic_cast<IndigoParser::AssignmentExpressionContext*>(ctx)) {
            if (!item->assignmentOperator())
                return expression(item->logicalOrExpression());
            return m_arena.make<AssignmentExpr>(
                assignmentOp(item->assignmentOperator()->getStart()->getType()),
                assignable(item->assignableExpression()), expression(item->assignmentExpression()),
                span(item));
        }
        const auto rule = ctx->getRuleIndex();
        if (rule >= IndigoParser::RuleLogicalOrExpression &&
            rule <= IndigoParser::RuleMultiplicativeExpression) {
            auto* out = expression(dynamic_cast<antlr4::ParserRuleContext*>(ctx->children[0]));
            for (std::size_t i = 1; i < ctx->children.size(); i += 2) {
                auto* op = dynamic_cast<antlr4::tree::TerminalNode*>(ctx->children[i]);
                auto* rhs = expression(dynamic_cast<antlr4::ParserRuleContext*>(ctx->children[i + 1]));
                out = m_arena.make<BinaryExpr>(binaryOp(op->getSymbol()->getType()), out, rhs,
                    SourceSpan{ out->span.begin, rhs->span.end });
            }
            return out;
        }
        if (auto* item = dynamic_cast<IndigoParser::PrefixExpressionContext*>(ctx)) {
            if (item->postfixExpression())
                return expression(item->postfixExpression());
            return m_arena.make<UnaryExpr>(unaryOp(item->getStart()->getType()),
                UnaryPosition::kPrefix,
                expression(item->prefixExpression()), span(item));
        }
        if (auto* item = dynamic_cast<IndigoParser::PostfixExpressionContext*>(ctx)) {
            auto* out = primary(item->primaryExpression());
            for (auto* part : item->postfixPart()) {
                SourceSpan location{ out->span.begin, span(part).end };
                if (part->LPAREN()) {
                    auto* call = m_arena.make<CallExpr>(out, m_arena.resource(), location);
                    if (part->argumentList())
                        for (auto* arg : part->argumentList()->expression())
                            call->arguments.push_back(expression(arg));
                    out = call;
                }
                else if (part->LBRACKET())
                    out = m_arena.make<IndexExpr>(out, expression(part->expression()), location);
                else if (part->DOT())
                    out = m_arena.make<MemberExpr>(
                        out, identifier(part->IDENTIFIER()->getSymbol()), location);
                else
                    out = m_arena.make<UnaryExpr>(unaryOp(part->getStart()->getType()),
                        UnaryPosition::kPostfix, out, location);
            }
            return out;
        }
        if (auto* item = dynamic_cast<IndigoParser::PrimaryExpressionContext*>(ctx))
            return primary(item);
        if (auto* item = dynamic_cast<IndigoParser::AssignableExpressionContext*>(ctx))
            return assignable(item);
        if (auto* item = dynamic_cast<IndigoParser::QueryExpressionContext*>(ctx))
            return query(item);
        throw SourceError("unsupported expression", span(ctx));
    }
    Expr* AstBuilder::primary(IndigoParser::PrimaryExpressionContext* ctx)
    {
        if (auto* literal = ctx->literal()) {
            const auto raw = literal->getText();
            auto kind = LiteralKind::kInteger;
            try {
                if (literal->STRING_LITERAL())
                    return m_arena.make<StringLiteralExpr>(raw, decodeStringLiteral(raw),
                        m_arena.resource(), span(literal));
                if (literal->CHAR_LITERAL()) {
                    (void)decodeCharLiteral(raw);
                    kind = LiteralKind::kChar;
                }
                else if (literal->FLOAT_LITERAL())
                    kind = LiteralKind::kFloat;
                else if (literal->TRUE() || literal->FALSE())
                    kind = LiteralKind::kBool;
                else if (literal->NULL_())
                    kind = LiteralKind::kNull;
            }
            catch (const SourceError& error) {
                throw SourceError(error.what(), span(literal));
            }
            return m_arena.make<LiteralExpr>(kind,
                kind == LiteralKind::kBool ? lower(raw) : raw,
                m_arena.resource(), span(literal));
        }
        if (ctx->queryExpression())
            return query(ctx->queryExpression());
        if (ctx->expression()) {
            auto* out = expression(ctx->expression());
            out->span = span(ctx);
            return out;
        }
        if (auto* item = ctx->objectOrArrayNew()) {
            QualifiedName name(m_arena.resource());
            if (item->qualifiedName())
                name = qualifiedName(item->qualifiedName());
            else {
                auto part = identifier(item->builtinType()->getStart());
                part.text = lower(item->builtinType()->getText());
                name.parts.push_back(std::move(part));
            }
            if (item->objectInitializer()) {
                auto* out =
                    m_arena.make<NewObjectExpr>(std::move(name), m_arena.resource(), span(ctx));
                fields(item->objectInitializer()->objectInitializerEntry(), out->fields);
                return out;
            }
            auto* out = m_arena.make<NewArrayExpr>(std::move(name), m_arena.resource(), span(ctx));
            out->initialLength = expression(item->expression());
            if (item->arrayInitializer())
                for (auto* value : item->arrayInitializer()->expression())
                    out->elements.push_back(expression(value));
            return out;
        }
        auto name = identifier(ctx->getStart());
        if (ctx->builtinType() || ctx->COUNT())
            name.text = lower(std::string(name.text));
        return m_arena.make<IdentifierExpr>(std::move(name), span(ctx));
    }
    Expr* AstBuilder::query(IndigoParser::QueryExpressionContext* ctx)
    {
        auto* from = ctx->fromClause();
        auto* out =
            m_arena.make<QueryExpr>(FromClause(qualifiedName(from->qualifiedName()),
                identifier(from->IDENTIFIER()->getSymbol())),
                m_arena.resource(), span(ctx));
        if (auto* prefix = ctx->queryResultPrefix()) {
            if (prefix->FIRST())
                out->mode = QueryResultMode::kFirst;
            if (prefix->SINGLE())
                out->mode = QueryResultMode::kSingle;
            if (prefix->COUNT())
                out->mode = QueryResultMode::kCount;
            if (prefix->EXISTS())
                out->mode = QueryResultMode::kExists;
        }
        for (auto* item : ctx->joinClause()) {
            JoinClause join(qualifiedName(item->qualifiedName()),
                identifier(item->IDENTIFIER()->getSymbol()));
            join.kind = item->LEFT() ? JoinKind::kLeft : JoinKind::kInner;
            join.condition = expression(item->expression());
            out->joins.push_back(std::move(join));
        }
        if (ctx->whereClause())
            out->where = expression(ctx->whereClause()->expression());
        if (ctx->groupByClause())
            for (auto* item : ctx->groupByClause()->expressionList()->expression())
                out->groupBy.push_back(expression(item));
        if (ctx->havingClause())
            out->having = expression(ctx->havingClause()->expression());
        if (ctx->orderClause())
            for (auto* item : ctx->orderClause()->orderItem())
                out->orderBy.push_back(
                    { expression(item->expression()), item->DESC() ? OrderDirection::kDescending
                                                                  : OrderDirection::kAscending });
        if (ctx->skipClause())
            out->skip = expression(ctx->skipClause()->expression());
        if (ctx->takeClause())
            out->take = expression(ctx->takeClause()->expression());
        auto* select = ctx->selectClause();
        out->distinct = select->DISTINCT() != nullptr;
        auto* projection = select->projectionExpression();
        if (projection->expression())
            out->projection = expression(projection->expression());
        else {
            auto* record = m_arena.make<AnonymousObjectExpr>(m_arena.resource(), span(projection));
            fields(projection->anonymousObjectExpr()->objectInitializerEntry(), record->fields);
            out->projection = record;
        }
        return out;
    }
    std::any AstBuilder::visitQueryExpression(IndigoParser::QueryExpressionContext* ctx)
    {
        return query(ctx);
    }
    std::any AstBuilder::visitAssignmentExpression(IndigoParser::AssignmentExpressionContext* ctx)
    {
        return expression(ctx);
    }
    std::any AstBuilder::visitLogicalOrExpression(IndigoParser::LogicalOrExpressionContext* ctx)
    {
        return expression(ctx);
    }
    std::any AstBuilder::visitPrimaryExpression(IndigoParser::PrimaryExpressionContext* ctx)
    {
        return primary(ctx);
    }
} // namespace indigo
