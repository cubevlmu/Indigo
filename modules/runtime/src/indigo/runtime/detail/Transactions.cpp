/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/runtime/detail/Transactions.hpp"
#include "indigo/runtime/Error.hpp"

#include <algorithm>

namespace indigo {

    void Transactions::begin(std::shared_ptr<DatabaseConnection> connection)
    {
        if (!connection)
            throw RuntimeError("transaction connection must not be null");
        Frame frame{ std::move(connection),{} };
        const bool nested = std::any_of(m_frames.begin(), m_frames.end(), [&](const Frame& active) {
            return active.connection == frame.connection;
            });
        if (nested)
            frame.savepoint = "indigo_sp_" + std::to_string(++m_nextSavepoint);
        // Reserve before issuing SQL, so allocation failure cannot lose an active frame.
        m_frames.reserve(m_frames.size() + 1);
        frame.connection->executeRaw(nested ? "SAVEPOINT " + frame.savepoint
            : frame.connection->dialect() == SqlDialect::kMySQL
            ? "START TRANSACTION" : "BEGIN TRANSACTION");
        m_frames.push_back(std::move(frame));
    }

    void Transactions::commit()
    {
        if (m_frames.empty())
            throw RuntimeError("TxCommit without active transaction");
        const auto& frame = m_frames.back();
        frame.connection->executeRaw(
            frame.savepoint.empty() ? "COMMIT" : "RELEASE SAVEPOINT " + frame.savepoint);
        m_frames.pop_back();
    }

    void Transactions::rollback()
    {
        if (m_frames.empty())
            throw RuntimeError("TxRollback without active transaction");
        const auto& frame = m_frames.back();
        if (frame.savepoint.empty())
            frame.connection->executeRaw("ROLLBACK");
        else {
            frame.connection->executeRaw("ROLLBACK TO SAVEPOINT " + frame.savepoint);
            frame.connection->executeRaw("RELEASE SAVEPOINT " + frame.savepoint);
        }
        m_frames.pop_back();
    }

    void Transactions::rollbackToDepth(std::size_t depth) noexcept
    {
        while (m_frames.size() > depth) {
            try {
                rollback();
            }
            catch (...) {
                m_cleanupFailed = true;
                m_frames.pop_back();
            }
        }
    }

    void TransactionCheckpoint::complete()
    {
        if (m_transactions.size() != m_depth)
            throw RuntimeError("execution returned with an open transaction");
        m_complete = true;
    }

} // namespace indigo
