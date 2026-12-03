/*
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */
#pragma once
#include "IndigoLexer.h"
#include "IndigoParser.h"
#include <antlr4-runtime.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace indigo {
struct LexedToken
{
    std::size_t type{};
    std::size_t channel{};
    std::string text;
    std::string symbolicName;
};

class ErrorListener final : public antlr4::BaseErrorListener
{
  public:
    struct Error
    {
        std::size_t line{};
        std::size_t column{};
        std::string message;
    };
    std::vector<Error> errors;
    void syntaxError(antlr4::Recognizer *,
                     antlr4::Token *,
                     std::size_t line,
                     std::size_t col,
                     const std::string &msg,
                     std::exception_ptr) override
    {
        errors.push_back({line, col, msg});
    }
};

inline std::vector<LexedToken> lex(std::string_view source, bool hidden = false)
{
    antlr4::ANTLRInputStream input{std::string(source)};
    IndigoLexer lexer(&input);
    antlr4::CommonTokenStream stream(&lexer);
    stream.fill();
    std::vector<LexedToken> out;
    for (auto *t : stream.getTokens()) {
        if (!t || t->getType() == antlr4::Token::EOF)
            continue;
        if (!hidden && t->getChannel() != antlr4::Token::DEFAULT_CHANNEL)
            continue;
        out.push_back({t->getType(),
                       t->getChannel(),
                       t->getText(),
                       std::string(lexer.getVocabulary().getSymbolicName(t->getType()))});
    }
    return out;
}

struct ParseResult
{
    std::unique_ptr<antlr4::ANTLRInputStream> input;
    std::unique_ptr<IndigoLexer> lexer;
    std::unique_ptr<antlr4::CommonTokenStream> tokens;
    std::unique_ptr<IndigoParser> parser;
    std::unique_ptr<ErrorListener> listener;
    IndigoParser::CompilationUnitContext *tree{};
    std::size_t syntaxErrors{};
};

inline ParseResult parse(std::string_view source)
{
    ParseResult r;
    r.input = std::make_unique<antlr4::ANTLRInputStream>(std::string(source));
    r.lexer = std::make_unique<IndigoLexer>(r.input.get());
    r.tokens = std::make_unique<antlr4::CommonTokenStream>(r.lexer.get());
    r.parser = std::make_unique<IndigoParser>(r.tokens.get());
    r.listener = std::make_unique<ErrorListener>();
    r.lexer->removeErrorListeners();
    r.parser->removeErrorListeners();
    r.lexer->addErrorListener(r.listener.get());
    r.parser->addErrorListener(r.listener.get());
    r.tree = r.parser->compilationUnit();
    r.syntaxErrors = r.listener->errors.size();
    return r;
}
inline bool parses(std::string_view source)
{
    return parse(source).syntaxErrors == 0;
}
} // namespace indigo
