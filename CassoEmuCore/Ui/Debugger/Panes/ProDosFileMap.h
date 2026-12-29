#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogBlock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosFileMap
//
//  The file each block of a ProDOS volume is in, from the blocks a program
//  read and wrote: a directory's block has its files' first blocks, and an
//  index block the rest of a file's. ProDOS reads both before a file's data, so
//  a block has its file at the time it was read, whatever is on the disk now.
//  A block with no file known is one whose directory wasn't read yet.
//
//  A drive can have several volumes, one after another; each starts two blocks
//  before the first block of its directory.
//
////////////////////////////////////////////////////////////////////////////////

class ProDosFileMap
{
public:
    static constexpr size_t  kBlockBytes = 512;

    void         Clear   () { m_roles.clear(); }

    //  A block a program read or wrote, and its bytes.
    void         Add     (uint32_t block, std::span<const Byte> bytes);

    //  "/SCSI/NET", "/SCSI/NET index", "/SCSI directory", or empty.
    std::string  GetName (uint32_t block) const;

    //  What a block is, without its place, or none if that isn't known.
    std::optional<LogBlock>  GetBlock (uint32_t block) const;

private:
    enum class Kind { Data, Index, MasterIndex, Extended, Directory, Bitmap };

    struct Role
    {
        Kind         kind = Kind::Data;
        std::string  path;
        uint32_t     base = 0;     // the volume's block 0
        uint32_t     node = 0;     // a bitmap block's place in the bitmap
    };

    static Word  GetWord     (std::span<const Byte> bytes, size_t at) { return (Word) (bytes[at] | (bytes[at + 1] << 8)); }
    static bool  IsVolume    (std::span<const Byte> bytes);
    static bool  TryGetKind  (Byte storage, Kind & outKind);

    void  AddBitmap    (const Role & directory, std::span<const Byte> bytes);
    void  AddDirectory (const Role & directory, std::span<const Byte> bytes);
    void  AddPointers  (const Role & index, std::span<const Byte> bytes);
    void  AddFork      (const Role & file, std::span<const Byte> bytes, size_t at);

    std::map<uint32_t, Role>  m_roles;
};
