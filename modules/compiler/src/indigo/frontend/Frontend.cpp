/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/frontend/AstBuilder.hpp"
#include "indigo/frontend/Frontend.hpp"
#include "indigo/frontend/SourceText.hpp"

#include "IndigoLexer.h"
#include "IndigoParser.h"

#include <antlr4-runtime.h>

namespace indigo {

    class ErrorCollector final : public antlr4::BaseErrorListener
    {
    public:
        ErrorCollector(std::vector<FrontendDiagnostic>& diagnostics, const AstBuilder& builder)
            : m_diagnostics(diagnostics), m_builder(builder)
        {
        }

        void syntaxError(antlr4::Recognizer*, antlr4::Token* offendingSymbol, size_t line,
            size_t charPositionInLine, const std::string& msg,
            std::exception_ptr) override
        {

            FrontendDiagnostic d;
            d.message = msg;
            d.span.begin.line = static_cast<u32>(line);
            d.span.begin.column = static_cast<u32>(charPositionInLine + 1);

            if (offendingSymbol) {
                d.span = m_builder.tokenSpan(offendingSymbol);
            }

            m_diagnostics.push_back(std::move(d));
        }

    private:
        std::vector<FrontendDiagnostic>& m_diagnostics;
        const AstBuilder& m_builder;
    };

    ParseResult parseSource(std::string_view source, AstArena& arena)
    {

        ParseResult result;

        SourcePosition position;
        bool previousCR = false;
        for (std::size_t offset = 0; offset < source.size();) {
            position.offset = static_cast<u32>(offset);
            try {
                const auto scalar = nextScalar(source, offset);
                if (scalar == 0)
                    throw SourceError("raw NUL is not allowed in source; use an escape in literals");
                if (scalar == '\r' || (scalar == '\n' && !previousCR)) {
                    ++position.line;
                    position.column = 1;
                }
                else if (scalar != '\n') {
                    ++position.column;
                }
                previousCR = scalar == '\r';
            }
            catch (const SourceError& error) {
                FrontendDiagnostic diagnostic;
                diagnostic.message = error.what();
                diagnostic.span = { position, position };
                result.diagnostics.push_back(std::move(diagnostic));
                return result;
            }
        }

        antlr4::ANTLRInputStream input{ std::string(source) };

        IndigoLexer lexer(&input);
        lexer.removeErrorListeners();

        antlr4::CommonTokenStream tokens(&lexer);

        IndigoParser parser(&tokens);
        parser.removeErrorListeners();

        AstBuilder builder(arena, source);
        ErrorCollector errors(result.diagnostics, builder);
        lexer.addErrorListener(&errors);
        parser.addErrorListener(&errors);

        auto* tree = parser.compilationUnit();

        if (!result.diagnostics.empty()) {
            return result;
        }

        try {
            result.module = builder.build(tree);
        }
        catch (const SourceError& error) {
            FrontendDiagnostic diagnostic;
            diagnostic.message = error.what();
            diagnostic.span = error.source;
            result.diagnostics.push_back(std::move(diagnostic));
        }
        return result;
    }

} // namespace indigo
