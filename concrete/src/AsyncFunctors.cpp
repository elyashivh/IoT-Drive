#include <cstring>
#include <cerrno>
#include <iostream>

#include "AsyncFunctors.hpp"
#include "Handleton.hpp"
#include "ResponseManager.hpp"

namespace ilrd_166_7
{
    AsyncFunctorRead::AsyncFunctorRead(
        const UID &uid,
        const char *handle,
        std::shared_ptr<IMinionProxy> backup_minion,
        size_t backup_offset,
        size_t size)
        : m_uid(uid),
          m_counter(0),
          m_tried_backup(false),
          m_failures_before_backup(0),
          m_backup_minion(std::move(backup_minion)),
          m_backup_offset(backup_offset),
          m_size(size)
    {
        memcpy(m_nbd_uid, handle, NBD_SIZE);
    }

    bool AsyncFunctorRead::operator()()
    {
        auto response_manager = Handleton<ResponseManager>::GetInstance();

        ++m_counter;

        auto state = response_manager->GetState(m_uid);

        if (!state.m_pending)
        {
            // ResponseManager already sent the data to the kernel.
            return false;
        }

        if (!m_tried_backup)
        {
            if (state.m_failures > 0 || m_counter > FAILOVER_TICKS)
            {
                std::cerr << "AsyncFunctorRead: primary minion failed, reading from backup" << std::endl;

                // Same UID, so whichever copy answers first completes the request.
                m_tried_backup = true;
                m_failures_before_backup = state.m_failures;
                m_counter = 0;
                m_backup_minion->Read(m_uid, m_backup_offset, m_size);
            }

            return true;
        }

        if (state.m_failures > m_failures_before_backup || m_counter > FAULT_TOLERANCE)
        {
            std::cerr << "AsyncFunctorRead: FAILURE" << std::endl;

            // Only reply if a response did not win the race in the meantime.
            if (response_manager->Unregister(m_uid))
            {
                Handleton<NBDProxy>::GetInstance()->StatusResponse(m_nbd_uid, EIO);
            }

            return false;
        }

        return true;
    }

    AsyncFunctorWrite::AsyncFunctorWrite(
        const UID &main_uid,
        const UID &backup_uid,
        const char *handle) : m_uid_1(main_uid), m_uid_2(backup_uid), m_counter(0)
    {
        memcpy(m_nbd_uid, handle, NBD_SIZE);
    }

    bool AsyncFunctorWrite::operator()()
    {
        auto response_manager = Handleton<ResponseManager>::GetInstance();

        ++m_counter;

        auto state_1 = response_manager->GetState(m_uid_1);
        auto state_2 = response_manager->GetState(m_uid_2);

        bool waiting_1 = state_1.m_pending && state_1.m_failures == 0;
        bool waiting_2 = state_2.m_pending && state_2.m_failures == 0;

        if (!waiting_1 && !waiting_2)
        {
            // Both minions answered. The write succeeds only if both copies were stored.
            bool success = !state_1.m_pending && !state_2.m_pending;

            response_manager->Unregister(m_uid_1);
            response_manager->Unregister(m_uid_2);

            if (!success)
            {
                std::cerr << "AsyncFunctorWrite: minion reported write failure" << std::endl;
            }

            Handleton<NBDProxy>::GetInstance()->StatusResponse(m_nbd_uid, success ? 0 : EIO);

            return false;
        }

        if (m_counter > FAULT_TOLERANCE)
        {
            std::cerr << "AsyncFunctorWrite: FAILURE" << std::endl;

            response_manager->Unregister(m_uid_1);
            response_manager->Unregister(m_uid_2);
            Handleton<NBDProxy>::GetInstance()->StatusResponse(m_nbd_uid, EIO);

            return false;
        }

        return true;
    }
}
