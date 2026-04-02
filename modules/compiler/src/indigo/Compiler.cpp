/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/Compiler.hpp"
#include "indigo/FileIO.hpp"
#include "indigo/frontend/Frontend.hpp"
#include "indigo/ir/Lowering.hpp"
#include "indigo/ir/Validator.hpp"
#include "indigo/semantic/ControlFlowChecker.hpp"
#include "indigo/semantic/DatabaseSemanticChecker.hpp"
#include "indigo/semantic/DeclarationCollector.hpp"
#include "indigo/semantic/ImportResolver.hpp"
#include "indigo/semantic/SymbolBinder.hpp"
#include "indigo/semantic/TypeChecker.hpp"
#include "indigo/semantic/TypeResolver.hpp"

#include <ostream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace indigo
{

    static void printFrontendDiagnostics(const ParseResult& result, const std::string& path,
        std::ostream& diagnostics)
    {
        for (const auto& diagnostic : result.diagnostics)
            diagnostics << path << ':' << diagnostic.span.begin.line << ':'
            << diagnostic.span.begin.column << ": error: " << diagnostic.message << '\n';
    }

    static void printSemanticDiagnostics(SemanticContext& context, std::ostream& diagnostics)
    {
        for (const auto& diagnostic : context.diagnostics().all())
        {
            const auto label = diagnostic.severity == DiagnosticSeverity::kError
                ? "error: " : "warning: ";
            diagnostics << label << diagnostic.message << " (line " << diagnostic.span.begin.line
                << ", column " << diagnostic.span.begin.column << ")\n";
        }
    }



    bool compileFile(const std::filesystem::path& path, Module& output, std::ostream& diagnostics)
    {
        std::vector<std::string> sourcePaths;
        return compileFile(path, output, diagnostics, sourcePaths);
    }

    bool compileFile(const std::filesystem::path& path, Module& output, std::ostream& diagnostics,
        std::vector<std::string>& sourcePaths)
    {
        AstArena arena;
        SemanticContext semanticContext;
        DeclarationCollector collector(semanticContext);
        const auto entryPath = std::filesystem::absolute(path).lexically_normal().generic_string();
        std::vector<std::string> pending{ entryPath };
        std::unordered_set<std::string> scheduled{ entryPath };
        // Load all source units before resolving imports. The shared arena keeps every
        // imported AST alive through semantic analysis and lowering.
        for (std::size_t i = 0; i < pending.size(); ++i) {
            const auto sourcePath = pending[i];
            std::vector<u8> bytes;
            if (!readFileBytes(sourcePath, bytes)) {
                diagnostics << "error: cannot read source file: " << sourcePath << "\n";
                return false;
            }
            const std::string source(bytes.begin(), bytes.end());
            const auto parsed = parseSource(source, arena);
            if (!parsed.ok()) {
                printFrontendDiagnostics(parsed, sourcePath, diagnostics);
                return false;
            }
            if (!collector.collect(*parsed.module, sourcePath)) {
                printSemanticDiagnostics(semanticContext, diagnostics);
                return false;
            }
            for (const auto* import : parsed.module->imports) {
                const std::string requested(import->path);
                if (requested.empty() || requested.find('\0') != std::string::npos) {
                    diagnostics << sourcePath << ':' << import->span.begin.line << ':'
                        << import->span.begin.column
                        << ": error: import path is empty or contains NUL\n";
                    return false;
                }
                const auto target = (std::filesystem::path(sourcePath).parent_path() / requested)
                    .lexically_normal()
                    .generic_string();
                if (scheduled.insert(target).second)
                    pending.push_back(target);
            }
        }

        ImportResolver imports(semanticContext);
        TypeResolver types(semanticContext);
        SymbolBinder binder(semanticContext);
        TypeChecker typeChecker(semanticContext);
        ControlFlowChecker controlFlow(semanticContext);
        DatabaseSemanticChecker databaseChecker(semanticContext);

        bool valid = imports.resolveAll() && types.resolveAll() && binder.bindAll() &&
            typeChecker.checkAll() && controlFlow.checkAll() && databaseChecker.checkAll();
        if (!valid || semanticContext.diagnostics().hasErrors()) {
            printSemanticDiagnostics(semanticContext, diagnostics);
            return false;
        }

        Module module;
        LoweringContext lowering(module, semanticContext);
        SchemaLowerer schemas(lowering);
        FunctionLowerer functions(lowering);
        valid = schemas.lower() && functions.declareFunctions() && functions.lowerFunctions();
        if (!valid) {
            for (const auto& issue : schemas.issues())
                diagnostics << "error: " << issue.message << "\n";
            for (const auto& issue : functions.issues())
                diagnostics << "error: " << issue.message << "\n";
        }
        if (!valid)
            return false;
        const auto issues = Validator{}.validate(module);
        for (const auto& issue : issues)
            diagnostics << "error: " << issue.message << "\n";
        if (!issues.empty())
            return false;
        output = std::move(module);
        sourcePaths = std::move(pending);
        return true;
    }

} // namespace indigo
