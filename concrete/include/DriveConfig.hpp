#pragma once

#include <cstddef>
#include <cstdint>

namespace ilrd_166_7
{
    /**
     * Single source of truth for the drive geometry and the network layout.
     * The master (RAIDManager, NBDServer, ResponseManager) and the minions
     * (MasterProxy) must agree on these values, so they all read them from here.
     */
    namespace config
    {
        constexpr size_t MB = 1 << 20;

        constexpr int MINION_NUM = 3;
        constexpr size_t BLOCK_SIZE = 4 * MB;               // one primary block per minion
        constexpr size_t MINION_SIZE = 2 * BLOCK_SIZE;      // primary block + backup of the previous minion
        constexpr size_t DRIVE_SIZE = MINION_NUM * BLOCK_SIZE;

        constexpr uint16_t MINION_BASE_PORT = 8000;         // minion N listens on 8000 + (N - 1) * 100
        constexpr uint16_t MINION_PORT_STEP = 100;
        constexpr uint16_t MASTER_RESPONSE_PORT = 8080;     // minions send responses here

        constexpr const char *MASTER_IP = "127.0.0.1";
        constexpr const char *MINION_IP = "127.0.0.1";

        // index is zero-based (minion 1 -> index 0)
        constexpr uint16_t MinionPort(int index)
        {
            return static_cast<uint16_t>(MINION_BASE_PORT + index * MINION_PORT_STEP);
        }
    } // config
} // ilrd_166_7
