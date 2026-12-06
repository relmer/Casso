#pragma once

#include "Pch.h"

#include "Devices/Disk/IBlockStore.h"
#include "Machines/Apple2/Common/VolumeImage.h"

class IDiskFileIo;
class IVolume;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockVolumeOpener
//
//  A large ProDOS or HFS volume of whole blocks, read through its file as
//  its blocks are touched rather than read whole: a .po, a .hdv, a .2mg in
//  ProDOS order, or a partition on a storage card.
//
//  A path with a container step, as a file inside an archive, is read whole,
//  as is an image smaller than kMinBytes, where a whole read costs nothing. A
//  file system chosen for the image other than ProDOS or HFS is honored.
//
////////////////////////////////////////////////////////////////////////////////

class BlockVolumeOpener
{
public:
    static constexpr uint64_t  kMinBytes = 1024 * 1024;

    //  False, with nothing opened, for any other image. `outStore` must
    //  outlive `outVolume`.
    static bool  TryOpen (IDiskFileIo                    & fileIo,
                          const std::string              & imagePath,
                          VolumeKind                       choice,
                          std::unique_ptr<IBlockStore>   & outStore,
                          std::unique_ptr<IVolume>       & outVolume,
                          VolumeKind                     & outKind);

    //  The blocks every change to the volume directory or the free space
    //  writes: for HFS, the master directory block, and for ProDOS, the
    //  volume directory's blocks and the volume bitmap. False for an image
    //  TryOpen doesn't open.
    static bool  TryReadKeyBlocks      (IDiskFileIo & fileIo, const std::string & imagePath, std::vector<Byte> & outBytes);
    static bool  TryReadStoreKeyBlocks (IBlockStore & store, std::vector<Byte> & outBytes);

private:
    //  A ProDOS volume directory block's next block, and the volume header's
    //  bitmap block and block count. A chain longer than kMaxDirectoryBlocks
    //  is damaged.
    static constexpr size_t    s_kNextBlockAt        = 2;
    static constexpr size_t    s_kBitmapBlockAt      = 0x27;
    static constexpr size_t    s_kTotalBlocksAt      = 0x29;
    static constexpr uint32_t  s_kBlocksPerBitmap    = 4096;
    static constexpr uint32_t  s_kMaxDirectoryBlocks = 64;
    static constexpr uint32_t  s_kVolumeKeyBlock     = 2;

    //  The .2mg header's fields: the image format and where the volume
    //  starts.
    static constexpr size_t    s_k2mgHeaderBytes = 64;
    static constexpr size_t    s_k2mgFormat      = 0x0C;
    static constexpr size_t    s_k2mgDataOffset  = 0x18;
    static constexpr uint32_t  s_k2mgProDosOrder = 1;

    //  A ProDOS volume's directory header, the key block's first entry, and
    //  its storage type in the high nibble.
    static constexpr size_t    s_kVolumeHeaderAt   = 2 * 512 + 4;
    static constexpr Byte      s_kVolumeHeaderType = 0xF0;

    static uint32_t  ReadLong (const std::vector<Byte> & bytes, size_t at);
};
