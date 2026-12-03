/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/runtime/database/Connection.hpp>

namespace indigo {

    class Transactions final
    {
    public:
        void begin(std::shared_ptr<DatabaseConnection> connection);
        void commit();
        void rollback();
        void rollbackToDepth(std::size_t depth) noexcept;
        std::size_t size() const noexcept
        {
            return m_frames.size();
        }
        bool empty() const noexcept
        {
            return m_frames.empty();
        }
        bool cleanupFailed() const noexcept
        {
            return m_cleanupFailed;
        }

    private:
        struct Frame
        {
            std::shared_ptr<DatabaseConnection> connection;
            std::string savepoint;
        };
        std::vector<Frame> m_frames;
        std::uint64_t m_nextSavepoint = 0;
        bool m_cleanupFailed = false;
    };

    // A call or initializer must leave the same transaction depth it entered with.
    // An exception rolls back only the frames created inside this checkpoint.
    class TransactionCheckpoint final
    {
    public:
        explicit TransactionCheckpoint(Transactions& transactions)
            : m_transactions(transactions), m_depth(transactions.size())
        {
        }
        ~TransactionCheckpoint()
        {
            if (!m_complete)
                m_transactions.rollbackToDepth(m_depth);
        }
        TransactionCheckpoint(const TransactionCheckpoint&) = delete;
        TransactionCheckpoint& operator=(const TransactionCheckpoint&) = delete;
        void complete();

    private:
        Transactions& m_transactions;
        std::size_t m_depth;
        bool m_complete = false;
    };

} // namespace indigo
