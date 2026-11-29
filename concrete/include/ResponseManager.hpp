#pragma once

#include <unordered_map>
#include <array>
#include <thread>
#include <arpa/inet.h>
#include <mutex>

#include "UID.hpp"
#include "Reactor.hpp"
#include "NBDProxy.hpp"
#include "ResponseMessage.hpp"

namespace ilrd_166_7
{
    class ResponseManager
    {
    public:
        explicit ResponseManager();
        ~ResponseManager();

        struct State
        {
            bool m_pending;   // false: a successful response arrived and the command is done
            int m_failures;   // number of responses that reported a failure
        };

        void RegisterUID(const UID &command_uid, const char *nbd_uid);
        State GetState(const UID &command_uid);

        // Removes the command. Returns true if it was still registered, i.e. the
        // caller now owns the (single) reply to the kernel for it.
        bool Unregister(const UID &command_uid);

    private:
        struct Entry
        {
            std::array<char, 8> m_nbd_uid;
            int m_failures;
        };

        std::mutex m_lock;
        std::unordered_map<UID, Entry> m_command_uid_map;

        struct sockaddr_in m_master_add{};
        int m_udp;

        LinuxListener m_listener;
        Reactor m_reactor;
        std::thread m_thread;

        std::shared_ptr<AbstractResponseMessage> GetMessageObj();

        void GotResponse(int, Mode);
    }; // ResponseManager
} // ilrd_166_7
