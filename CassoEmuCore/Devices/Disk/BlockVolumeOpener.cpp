#include "Pch.h"

#include "Devices/Disk/BlockVolumeOpener.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/FileBlockStore.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"
#include "Devices/Disk/Partitions/SiderLayout.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Machines/Apple2/Common/HfsVolume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockVolumeOpener::TryOpen
//
////////////////////////////////////////////////////////////////////////////////

bool BlockVolumeOpener::TryOpen (IDiskFileIo                    & fileIo,
                                 const std::string              & imagePath,
                                 VolumeKind                       choice,
                                 std::unique_ptr<IBlockStore>   & outStore,
                                 std::unique_ptr<IVolume>       & outVolume,
                                 VolumeKind                     & outKind)
{
    HRESULT             hr       = S_OK;
    std::string         lower    = imagePath;
    bool                isCard   = PhysicalCards::IsOnCard (TextEncoding::NarrowToWide (imagePath));
    bool                isBlocks = false;
    bool                is2mg    = false;
    bool                isProDos = false;
    bool                isHfs    = false;
    bool                isSider  = false;
    uint64_t            offset   = 0;
    uint64_t            length   = 0;
    FileStamp           stamp;
    std::vector<Byte>   header (s_k2mgHeaderBytes);



    outStore.reset();
    outVolume.reset();
    outKind = VolumeKind::Unknown;

    std::transform (lower.begin(), lower.end(), lower.begin(), [] (char c) { return (char) std::tolower ((unsigned char) c); });

    is2mg    = lower.ends_with (".2mg");
    isBlocks = lower.ends_with (".po") || lower.ends_with (".hdv") || is2mg;

    BAIL_OUT_IF (choice != VolumeKind::Unknown && choice != VolumeKind::ProDos && choice != VolumeKind::Hfs, S_OK);
    BAIL_OUT_IF (!isBlocks || (lower.find ('|') != std::string::npos && !isCard), S_OK);

    hr = fileIo.Stat (imagePath, stamp);
    CHR (hr);

    length = stamp.sizeBytes;

    if (is2mg)
    {
        BAIL_OUT_IF (length < s_k2mgHeaderBytes, S_OK);

        hr = fileIo.ReadAt (imagePath, 0, header);
        CHR (hr);

        BAIL_OUT_IF (!std::equal (header.begin(), header.begin() + 4, "2IMG") || ReadLong (header, s_k2mgFormat) != s_k2mgProDosOrder, S_OK);

        offset = ReadLong (header, s_k2mgDataOffset);
        length = BlockImageFile::GetTwoImgDataBytes (header);

        BAIL_OUT_IF (offset + length > stamp.sizeBytes, S_OK);
    }

    BAIL_OUT_IF (length < kMinBytes, S_OK);

    outStore = std::make_unique<FileBlockStore> (fileIo, imagePath, offset, (uint32_t) std::min<uint64_t> (length / IBlockStore::kBlockBytes, UINT32_MAX));

    //  A .hdv that is a Sider drive is a set of partitions, not one volume.
    hr = SiderLayout::IsDrive (*outStore, isSider);
    CHR (hr);

    BAIL_OUT_IF (isSider, S_OK);

    {
        BlockImage  image (*outStore);

        //  HFS first. The byte a ProDOS volume header's storage type is in is
        //  part of an HFS volume's creation date, so it can read as ProDOS's
        //  for an hour at a time. A ProDOS volume can't have HFS's signature,
        //  since its first word there is a block pointer of 0.
        isHfs    = choice != VolumeKind::ProDos && HfsVolume::IsFound (image);
        isProDos = !isHfs && (image[s_kVolumeHeaderAt] & 0xF0) == s_kVolumeHeaderType;

        if (isHfs)
        {
            outVolume = std::make_unique<HfsVolume> (image);
            outKind   = VolumeKind::Hfs;
        }
        else if (isProDos && choice != VolumeKind::Hfs)
        {
            outVolume = std::make_unique<ProDosVolume> (image);
            outKind   = VolumeKind::ProDos;
        }
    }

Error:
    if (outVolume == nullptr)
    {
        outStore.reset();
    }

    return outVolume != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockVolumeOpener::TryReadKeyBlocks
//
////////////////////////////////////////////////////////////////////////////////

bool BlockVolumeOpener::TryReadKeyBlocks (IDiskFileIo & fileIo, const std::string & imagePath, std::vector<Byte> & outBytes)
{
    bool                          isOpen = false;
    VolumeKind                    kind   = VolumeKind::Unknown;
    std::unique_ptr<IBlockStore>  store;
    std::unique_ptr<IVolume>      volume;



    outBytes.clear();

    isOpen = TryOpen (fileIo, imagePath, VolumeKind::Unknown, store, volume, kind);

    return isOpen && TryReadStoreKeyBlocks (*store, outBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockVolumeOpener::TryReadStoreKeyBlocks
//
//  The volume's kind is found as TryOpen finds it: HFS first.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockVolumeOpener::TryReadStoreKeyBlocks (IBlockStore & store, std::vector<Byte> & outBytes)
{
    HRESULT            hr       = S_OK;
    bool               isHfs    = false;
    bool               isProDos = false;
    uint32_t           next     = 0;
    uint32_t           bitmap   = 0;
    uint32_t           bitmaps  = 0;
    uint32_t           count    = store.GetBlockCount();
    std::vector<Byte>  block (IBlockStore::kBlockBytes);



    outBytes.clear();
    CBR (count > s_kVolumeKeyBlock);

    {
        BlockImage  image (store);

        isHfs    = HfsVolume::IsFound (image);
        isProDos = !isHfs && (image[s_kVolumeHeaderAt] & 0xF0) == s_kVolumeHeaderType;
    }

    CBR (isHfs || isProDos);

    outBytes.push_back ((Byte) (isHfs ? VolumeKind::Hfs : VolumeKind::ProDos));

    hr = store.ReadBlocks (s_kVolumeKeyBlock, 1, block);
    CHR (hr);

    outBytes.insert (outBytes.end(), block.begin(), block.end());
    BAIL_OUT_IF (isHfs, S_OK);

    bitmap  = (uint32_t) block[s_kBitmapBlockAt] | ((uint32_t) block[s_kBitmapBlockAt + 1] << 8);
    bitmaps = (((uint32_t) block[s_kTotalBlocksAt] | ((uint32_t) block[s_kTotalBlocksAt + 1] << 8)) + s_kBlocksPerBitmap - 1) / s_kBlocksPerBitmap;
    next    = (uint32_t) block[s_kNextBlockAt] | ((uint32_t) block[s_kNextBlockAt + 1] << 8);

    for (uint32_t i = 1; i < s_kMaxDirectoryBlocks && next != 0 && next < count; i++)
    {
        hr = store.ReadBlocks (next, 1, block);
        CHR (hr);

        outBytes.insert (outBytes.end(), block.begin(), block.end());
        next = (uint32_t) block[s_kNextBlockAt] | ((uint32_t) block[s_kNextBlockAt + 1] << 8);
    }

    for (uint32_t i = 0; i < bitmaps && bitmap + i < count; i++)
    {
        hr = store.ReadBlocks (bitmap + i, 1, block);
        CHR (hr);

        outBytes.insert (outBytes.end(), block.begin(), block.end());
    }

Error:
    if (FAILED (hr))
    {
        outBytes.clear();
    }

    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockVolumeOpener::ReadLong
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockVolumeOpener::ReadLong (const std::vector<Byte> & bytes, size_t at)
{
    return (uint32_t) bytes[at] | ((uint32_t) bytes[at + 1] << 8) | ((uint32_t) bytes[at + 2] << 16) | ((uint32_t) bytes[at + 3] << 24);
}
