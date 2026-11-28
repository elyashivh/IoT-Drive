#include <cstring>
#include <iostream>
#include <array>
#include <vector>

#include "NetworkUtils.h"
#include "Handleton.hpp"
#include "Factory.hpp"
#include "NBDProxy.hpp"
#include "DriveConfig.hpp"
#include "ResponseManager.hpp"

using namespace std;
namespace ilrd_166_7
{
    ResponseManager::ResponseManager() : m_reactor(&m_listener)
    {
        m_udp = SocketCreate(SOCK_DGRAM, &m_master_add, config::MASTER_RESPONSE_PORT);
        SocketBind(m_udp, &m_master_add);

        m_reactor.Register(
            m_udp,
            Mode::READ,
            [this](int fd, Mode mode) { GotResponse(fd, mode); }
        );

        m_thread = std::thread([this]() { m_reactor.Run(); });
    }

    ResponseManager::~ResponseManager()
    {
        // Stop the reactor before closing its socket, otherwise select() runs on
        // a closed fd and throws inside the reactor thread.
        m_reactor.Stop();

        if (m_thread.joinable())
        {
            m_thread.join();
        }

        SocketClose(m_udp);
    }

    void ResponseManager::RegisterUID(const UID &command_uid, const char *nbd_uid)
    {
        lock_guard<std::mutex> lock(m_lock);

        Entry entry{};
        memcpy(entry.m_nbd_uid.data(), nbd_uid, entry.m_nbd_uid.size());
        entry.m_failures = 0;

        m_command_uid_map.insert({command_uid, entry});
    }

    ResponseManager::State ResponseManager::GetState(const UID &command_uid)
    {
        lock_guard<std::mutex> lock(m_lock);

        auto it = m_command_uid_map.find(command_uid);
        if (it == m_command_uid_map.end())
        {
            return {false, 0};
        }

        return {true, it->second.m_failures};
    }

    bool ResponseManager::Unregister(const UID &command_uid)
    {
        lock_guard<std::mutex> lock(m_lock);

        return m_command_uid_map.erase(command_uid) > 0;
    }

    void ResponseManager::GotResponse(int fd, Mode mode)
    {
        (void)mode;
        (void)fd;

        try
        {
            auto msg = GetMessageObj();

            auto nbd_proxy = Handleton<NBDProxy>::GetInstance();

            lock_guard<std::mutex> lock(m_lock);

            auto it = m_command_uid_map.find(msg->GetUID());
            if (it == m_command_uid_map.end())
            {
                // Late or duplicate response (the command already finished or timed out).
                return;
            }

            // Minions send status 1 on success, 0 on failure.
            if (msg->GetStatus() == 0)
            {
                // Leave the command registered; its async functor decides whether
                // to retry on the backup minion or fail the request.
                ++it->second.m_failures;
                return;
            }

            if (msg->GetKey() == AbstractResponseMessage::MSG_TYPE::READ)
            {
                nbd_proxy->ReadResponse(
                    it->second.m_nbd_uid.data(),
                    msg->GetSize(),
                    dynamic_pointer_cast<ResponseReadMessage>(msg)->GetBuffer()
                );
            }

            m_command_uid_map.erase(it);
        }

        catch (const std::exception &e)
        {
            std::cerr << "GotResponse - Exception Message: " << e.what() << std::endl;
        }
    }

    std::shared_ptr<AbstractResponseMessage> ResponseManager::GetMessageObj()
    {
        uint32_t size = 0;
        UDPReceiveFrom(m_udp, (char *)&size, sizeof(uint32_t), MSG_PEEK, nullptr);

        std::vector<char> buffer(size);
        UDPReceiveFrom(m_udp, buffer.data(), size, 0, nullptr);

        auto msg_key = *(AbstractResponseMessage::MSG_TYPE *)(buffer.data() + sizeof(uint32_t));
        auto msg = Handleton<Factory<AbstractResponseMessage, AbstractResponseMessage::MSG_TYPE>>
            ::GetInstance()->Create(msg_key);

        msg->FromBuffer(buffer.data());

        return msg;
    }
}
