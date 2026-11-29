#include <iostream>
#include <cstring>
#include <cerrno>

#include "MasterWriteArgs.hpp"
#include "MasterReadArgs.hpp"
#include "ReadWriteCommand.hpp"
#include "Handleton.hpp"
#include "ResponseManager.hpp"
#include "RAIDManager.hpp"
#include "NBDProxy.hpp"
#include "UID.hpp"
#include "AsyncFunctors.hpp"

using namespace std;

namespace ilrd_166_7
{
    // Requests must stay inside one 4MB block (see RAIDManager::IsValidRange).
    // With max_sectors_kb=4 and an ext2 filesystem this holds; anything else is
    // rejected with EIO instead of silently overwriting another block's backup.
    static bool RejectIfInvalid(const char *nbd_uid, size_t offset, size_t size)
    {
        if (RAIDManager::IsValidRange(offset, size))
        {
            return false;
        }

        cerr << "Rejecting request: offset " << offset << " size " << size
             << " is outside the drive or crosses a block boundary" << endl;

        char handle[AsyncFunctorRead::NBD_SIZE];
        memcpy(handle, nbd_uid, sizeof(handle));
        Handleton<NBDProxy>::GetInstance()->StatusResponse(handle, EIO);

        return true;
    }

    asyncInjectionFunctor ReadCommand::Run(std::shared_ptr<IKeyArgs> args)
    {
        auto read_args = std::dynamic_pointer_cast<MasterReadArgs>(args);

        if (RejectIfInvalid(read_args->GetUid(), read_args->GetOffset(), read_args->GetSize()))
        {
            return nullptr;
        }

        auto data = Handleton<RAIDManager>::GetInstance()->GetMinionProxy(read_args->GetOffset());

        UID command_uid;

        Handleton<ResponseManager>::GetInstance()->RegisterUID(command_uid, read_args->GetUid());

        data.m_primaryMinion->Read(command_uid, data.m_primaryOffset, read_args->GetSize());

        return AsyncFunctorRead(
            command_uid,
            read_args->GetUid(),
            data.m_backupMinion,
            data.m_backupOffset,
            read_args->GetSize());
    }

    asyncInjectionFunctor WriteCommand::Run(std::shared_ptr<IKeyArgs> args)
    {
        auto write_args = std::dynamic_pointer_cast<MasterWriteArgs>(args);

        if (RejectIfInvalid(write_args->GetUid(), write_args->GetOffset(), write_args->GetSize()))
        {
            return nullptr;
        }

        auto data = Handleton<RAIDManager>::GetInstance()->GetMinionProxy(write_args->GetOffset());

        UID command_uid_1;
        UID command_uid_2;

        auto response_manager = Handleton<ResponseManager>::GetInstance();
        response_manager->RegisterUID(command_uid_1, write_args->GetUid());
        response_manager->RegisterUID(command_uid_2, write_args->GetUid());

        data.m_primaryMinion->Write(
            command_uid_1,
            data.m_primaryOffset,
            write_args->GetSize(),
            write_args->GetBuffer());

        data.m_backupMinion->Write(
            command_uid_2,
            data.m_backupOffset,
            write_args->GetSize(),
            write_args->GetBuffer());

        return AsyncFunctorWrite(command_uid_1, command_uid_2, write_args->GetUid());
    }

    std::shared_ptr<ICommand> ReadCommand::CreateReadCommand()
    {
        return std::make_shared<ReadCommand>();
    }

    std::shared_ptr<ICommand> WriteCommand::CreateWriteCommand()
    {
        return std::make_shared<WriteCommand>();
    }

} // ilrd_166_7
