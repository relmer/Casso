#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySideCache
//
//  The sectors read from the disk images beside a Wizardry IV or V saved game, by
//  path, size and modification time, so the next preview in the folder, the
//  character editor and a selection of another saved game there don't decode
//  the maze sides again. A file that isn't a maze side is stored with no
//  sectors, so it isn't decoded again either.
//
//  A file with another size or modification time is not found, and is read
//  again. The cache has the most recently used files, up to kEntries. Safe
//  to call from any thread.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySideCache
{
public:
    //  False when the file isn't stored. `outSectors` is empty for a file
    //  that isn't a maze side.
    static bool  Find     (const std::string & path, const FileStamp & stamp, std::vector<Byte> & outSectors);
    static bool  Contains (const std::string & path, const FileStamp & stamp);
    static void  Store    (const std::string & path, const FileStamp & stamp, const std::vector<Byte> & sectors);

    static constexpr size_t  kEntries = 1024;

private:
    struct Entry
    {
        FileStamp          stamp;
        std::vector<Byte>  sectors;
        uint64_t           lastUse = 0;
    };

    static Entry *  FindEntry (const std::string & path, const FileStamp & stamp);

    static std::mutex                    s_lock;
    static std::map<std::string, Entry>  s_entries;
    static uint64_t                      s_uses;
};
