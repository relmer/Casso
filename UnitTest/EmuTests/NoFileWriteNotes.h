#pragma once

#include "Pch.h"

#include "Devices/Disk/Store/DiskStoreInterfaces.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NoFileWriteNotes
//
//  For a flusher with no store.
//
////////////////////////////////////////////////////////////////////////////////

struct NoFileWriteNotes : public IFileWriteNotes
{
    void  NoteFileWritten (const string &, uint64_t, const ImageIdentity &) override {}
};
