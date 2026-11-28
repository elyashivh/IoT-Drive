#pragma once

#include <memory>
#include <cstddef>

#include "UID.hpp"
#include "IMinionProxy.hpp"

namespace ilrd_166_7
{
    // Both functors are polled by AsyncInjection every 10ms.
    // They return true to be polled again, false when the request is finished.

    struct AsyncFunctorRead
    {
    public:
        static const int FAILOVER_TICKS = 15;   // ~150ms before falling back to the backup minion
        static const int FAULT_TOLERANCE = 30;  // ~300ms for the backup before failing the request
        const static unsigned int NBD_SIZE = 8;

        AsyncFunctorRead(
            const UID &uid,
            const char *handle,
            std::shared_ptr<IMinionProxy> backup_minion,
            size_t backup_offset,
            size_t size);

        bool operator()();

    private:
        UID m_uid;
        int m_counter;
        bool m_tried_backup;
        int m_failures_before_backup;
        std::shared_ptr<IMinionProxy> m_backup_minion;
        size_t m_backup_offset;
        size_t m_size;
        char m_nbd_uid[NBD_SIZE];
    }; // AsyncFunctorRead

    struct AsyncFunctorWrite
    {
    public:
        static const int FAULT_TOLERANCE = 30;
        const static unsigned int NBD_SIZE = 8;

        AsyncFunctorWrite(const UID &main_uid, const UID &backup_uid, const char *handle);

        bool operator()();

    private:
        UID m_uid_1;
        UID m_uid_2;
        int m_counter;
        char m_nbd_uid[NBD_SIZE];
    }; // AsyncFunctorWrite
} // ilrd_166_7
