/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#include "indigo/semantic/Diagnostic.hpp"

namespace indigo
{

    void DiagnosticBag::error(DiagnosticCode code, SourceSpan span, std::string_view message)
    {

        Diagnostic d(m_mr);
        d.severity = DiagnosticSeverity::kError;
        d.code = code;
        d.span = span;
        d.message.assign(message);
        m_diagnostics.push_back(std::move(d));
    }

    void DiagnosticBag::warning(DiagnosticCode code, SourceSpan span, std::string_view message)
    {

        Diagnostic d(m_mr);
        d.severity = DiagnosticSeverity::kWarning;
        d.code = code;
        d.span = span;
        d.message.assign(message);
        m_diagnostics.push_back(std::move(d));
    }

    bool DiagnosticBag::hasErrors() const noexcept
    {
        for (const auto& d : m_diagnostics)
        {
            if (d.severity == DiagnosticSeverity::kError)
            {
                return true;
            }
        }
        return false;
    }

} // namespace indigo
