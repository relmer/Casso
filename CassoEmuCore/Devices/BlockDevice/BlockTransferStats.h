#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceEvent.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockTransferStats
//
//  A hard disk's last read or write and the bytes moved since the machine was
//  created, for the debugger's panel. It isn't saved with the machine's state.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockTransferStats
{
    BlockDeviceOp  lastOp       = BlockDeviceOp::Status;    // Read or Write once there was one
    uint32_t       firstBlock   = 0;
    uint32_t       blockCount   = 0;
    Byte           result       = 0;                        // the drive's error code, 0 for success
    uint64_t       bytesRead    = 0;
    uint64_t       bytesWritten = 0;

    bool  HasTransfer () const { return lastOp == BlockDeviceOp::Read || lastOp == BlockDeviceOp::Write; }

    //  A failed transfer is the last one, but doesn't count toward the bytes
    //  moved. An operation that moves no data changes nothing.
    void  Record (BlockDeviceOp op, uint32_t first, uint32_t count, Byte code, uint64_t bytes)
    {
        if (op != BlockDeviceOp::Read && op != BlockDeviceOp::Write)
        {
            return;
        }

        lastOp     = op;
        firstBlock = first;
        blockCount = count;
        result     = code;

        if (code == 0)
        {
            (op == BlockDeviceOp::Read ? bytesRead : bytesWritten) += bytes;
        }
    }
};
