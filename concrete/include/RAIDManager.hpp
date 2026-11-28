#pragma once

#include <vector>
#include <memory>

#include "IMinionProxy.hpp"

namespace ilrd_166_7
{
    class RAIDManager
    {
    public:
        explicit RAIDManager();

        struct Minions
        {
            std::shared_ptr<IMinionProxy> m_primaryMinion;
            std::shared_ptr<IMinionProxy> m_backupMinion;
            size_t m_primaryOffset;
            size_t m_backupOffset;
        };

        Minions GetMinionProxy(size_t offset);

        // True if [offset, offset + size) lies inside the drive and inside a
        // single block. A request crossing a block boundary would spill into the
        // next region of the minion's file (the backup copy of another block).
        static bool IsValidRange(size_t offset, size_t size);

    private:
        std::vector<std::shared_ptr<IMinionProxy>> m_minions;
    }; // RaidManager
} // ilrd_166_7
