#include "MinionProxy.hpp"
#include "RAIDManager.hpp"
#include "DriveConfig.hpp"

namespace ilrd_166_7
{
    RAIDManager::RAIDManager()
    {
        for (int i = 0; i < config::MINION_NUM; ++i)
        {
            m_minions.push_back(std::make_shared<MinionProxy>(config::MinionPort(i), config::MINION_IP));
        }
    }

    RAIDManager::Minions RAIDManager::GetMinionProxy(size_t offset)
    {
        Minions result = {};

        size_t block = offset / config::BLOCK_SIZE;

        result.m_primaryMinion = m_minions[block];
        result.m_primaryOffset = offset % config::BLOCK_SIZE;

        result.m_backupMinion = m_minions[(block + 1) % config::MINION_NUM];
        result.m_backupOffset = (offset % config::BLOCK_SIZE) + config::BLOCK_SIZE;

        return result;
    }

    bool RAIDManager::IsValidRange(size_t offset, size_t size)
    {
        if (size == 0 || offset >= config::DRIVE_SIZE || size > config::DRIVE_SIZE - offset)
        {
            return false;
        }

        return (offset % config::BLOCK_SIZE) + size <= config::BLOCK_SIZE;
    }
}
