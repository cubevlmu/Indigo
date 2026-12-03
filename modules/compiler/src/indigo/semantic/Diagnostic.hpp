/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/ast/Node.hpp>
#include <string>
#include <vector>

namespace indigo {

    enum class DiagnosticSeverity : u8
    {
        kWarning,
        kError,
    };

    enum class DiagnosticCode : u16
    {
        kDuplicateSymbol,
        kDuplicateTable,
        kDuplicateField,
        kDuplicateEnumMember,
        kDuplicateParameter,
        kDuplicateInit,
        kInvalidInitSignature,
        kConflictingMergedDeclaration,

        kSourcePathConflict,
        kImportNotFound,
        kSelfImport,
        kImportNameConflict,

        kUnknownType,
        kAmbiguousType,
        kInvalidTypeReference,
        kInvalidNullableType,

        kUndefinedSymbol,
        kAmbiguousSymbol,
        kDuplicateLocal,
        kParameterShadowing,
        kLocalShadowing,
        kUnknownMember,
        kInvalidMemberAccess,
        kNotCallable,
        kQuerySourceNotTable,
        kDuplicateQueryAlias,

        kTypeMismatch,
        kInvalidOperand,
        kInvalidAssignmentTarget,
        kCannotAssignConst,
        kArgumentCountMismatch,
        kNotAValue,
        kIntegerLiteralOutOfRange,
        kMissingInitializer,
        kCannotInferNull,
        kUnknownInitializerField,
        kDuplicateInitializerField,
        kMissingInitializerField,
        kInvalidArrayLength,
        kInvalidIndexType,
        kInvalidIndexTarget,
        kInvalidConversion,
        kNullableMemberAccess,
        kConditionNotBool,
        kMissingReturnValue,
        kUnexpectedReturnValue,
        kReturnTypeMismatch,
        kInvalidBuiltinUsage,
        kCircularTypeInference,
        kInvalidInsertValue,

        kMissingReturnPath,
        kUnreachableCode,
        kBreakOutsideLoop,
        kContinueOutsideLoop,
        kRollbackOutsideTransaction,
        kNestedTransaction,

        kUnsupportedDatabaseFieldType,
        kNullableNotNullConflict,
        kMultiplePrimaryKeys,
        kPrimaryKeyNullable,
        kInvalidAutoIncrement,
        kMultipleAutoIncrement,
        kUnknownConstraintField,
        kDuplicateConstraintField,
        kForeignKeyArityMismatch,
        kForeignKeyTypeMismatch,
        kForeignKeyTargetNotUnique,
        kForeignKeyTargetNotFound,
        kCrossDatabaseForeignKey,
        kDuplicateIndex,
        kInvalidDatabaseDefault,
        kSqlExpressionNotSupported,
        kInvalidUpdateTarget,
        kDuplicateUpdateField,
        kNullableInsertValue,

        kInternalError,
    };

    struct Diagnostic
    {
        DiagnosticSeverity severity = DiagnosticSeverity::kError;
        DiagnosticCode code = DiagnosticCode::kInternalError;
        SourceSpan span{};
        std::pmr::string message;

        explicit Diagnostic(std::pmr::memory_resource* mr) : message(mr)
        {
        }
    };

    class DiagnosticBag final
    {
    public:
        explicit DiagnosticBag(std::pmr::memory_resource* mr) : m_diagnostics(mr), m_mr(mr)
        {
        }

        void error(DiagnosticCode code, SourceSpan span, std::string_view message);
        void warning(DiagnosticCode code, SourceSpan span, std::string_view message);

        bool hasErrors() const noexcept;
        const std::pmr::vector<Diagnostic>& all() const noexcept
        {
            return m_diagnostics;
        }

    private:
        std::pmr::vector<Diagnostic> m_diagnostics;
        std::pmr::memory_resource* m_mr;
    };

} // namespace indigo
