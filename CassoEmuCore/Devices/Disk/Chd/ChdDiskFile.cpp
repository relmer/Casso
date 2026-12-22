#include "Pch.h"

#include "Devices/Disk/Chd/ChdDiskFile.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/SiderLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskFile::IsChdExtension
//
////////////////////////////////////////////////////////////////////////////////

bool ChdDiskFile::IsChdExtension (const std::string & path)
{
    static constexpr std::string_view  kExtension = ".chd";



    return path.size() > kExtension.size() && _stricmp (path.c_str() + path.size() - kExtension.size(), kExtension.data()) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskFile::ReadInfo
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdDiskFile::ReadInfo (std::span<const Byte> chd, ChdDiskInfo & outInfo, std::string & outError)
{
    HRESULT                   hr        = S_OK;
    uint32_t                  hunkBytes = 0;
    std::vector<ChdMetadata>  metadata;



    outInfo = {};

    hr = ChdImage::ReadLayout (chd, outInfo.logicalBytes, hunkBytes, outInfo.unitBytes, metadata, outError);
    CHR (hr);

    outInfo.hasGeometry = ChdImage::TryGetGeometry (metadata, outInfo.geometry);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskFile::Unpack
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdDiskFile::Unpack (std::span<const Byte> chd, std::vector<Byte> & outDisk, std::string & outError)
{
    HRESULT                   hr = S_OK;
    std::vector<ChdMetadata>  metadata;



    hr = ChdImage::Read (chd, outDisk, metadata, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskFile::CheckSider
//
//  The size and geometry are checked from the header and metadata first, so
//  a CHD file of another disk is declined before a hunk is decoded. With no
//  geometry, sector 1 has to be a Sider's partition table.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdDiskFile::CheckSider (std::span<const Byte> chd, std::string & outError)
{
    HRESULT            hr         = S_OK;
    ChdDiskInfo        info;
    std::vector<Byte>  disk;
    bool               isSized    = false;
    bool               isGeometry = false;
    bool               isDrive    = false;



    hr = ReadInfo (chd, info, outError);
    CHR (hr);

    isSized = SiderLayout::IsDriveSize (info.logicalBytes) && info.unitBytes == SiderLayout::kBytesASector;
    CBRFEx (isSized, HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME), outError = kNotSider);

    isGeometry = info.geometry.cylinders == SiderLayout::kCylinders && info.geometry.heads == SiderLayout::GetDriveHeads (info.logicalBytes) &&
                 info.geometry.sectors == SiderLayout::kSectorsATrack && info.geometry.sectorBytes == SiderLayout::kBytesASector;

    CBRFEx (!info.hasGeometry || isGeometry, HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME), outError = kNotSider);
    BAIL_OUT_IF (info.hasGeometry, S_OK);

    hr = Unpack (chd, disk, outError);
    CHR (hr);

    {
        MemoryBlockStore  store (std::move (disk));

        hr = SiderLayout::IsDrive (store, isDrive);
        CHRF (hr, outError = kNotSider);
    }

    CBRFEx (isDrive, HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME), outError = kNotSider);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskFile::CheckBlocks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdDiskFile::CheckBlocks (std::span<const Byte> chd, std::string_view driveLabel, std::string & outError)
{
    HRESULT      hr       = S_OK;
    ChdDiskInfo  info;
    bool         isBlocks = false;



    hr = ReadInfo (chd, info, outError);
    CHR (hr);

    isBlocks = info.unitBytes == kBlockBytes && info.logicalBytes % kBlockBytes == 0;
    CBRFEx (isBlocks, HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME),
            outError = std::format ("This CHD's sector size is not compatible with the {}.", driveLabel));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskFile::MakeDefaultGeometry
//
//  A Sider drive's size has the Sider's geometry. Any other disk has one
//  512-byte sector a track and one head, so the cylinders count its blocks.
//
////////////////////////////////////////////////////////////////////////////////

ChdGeometry ChdDiskFile::MakeDefaultGeometry (uint64_t diskBytes)
{
    ChdGeometry  geometry;



    if (SiderLayout::IsDriveSize (diskBytes))
    {
        geometry.cylinders   = SiderLayout::kCylinders;
        geometry.heads       = SiderLayout::GetDriveHeads (diskBytes);
        geometry.sectors     = SiderLayout::kSectorsATrack;
        geometry.sectorBytes = SiderLayout::kBytesASector;
    }
    else
    {
        geometry.cylinders   = (uint32_t) (diskBytes / kBlockBytes);
        geometry.heads       = 1;
        geometry.sectors     = 1;
        geometry.sectorBytes = kBlockBytes;
    }

    return geometry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdDiskFile::Pack
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdDiskFile::Pack (std::span<const Byte> original, std::span<const Byte> disk, std::vector<Byte> & outChd, std::string & outError)
{
    HRESULT                   hr        = S_OK;
    HRESULT                   hrLayout  = S_OK;
    uint64_t                  logical   = 0;
    uint32_t                  hunkBytes = ChdImage::kDefaultHunkBytes;
    uint32_t                  unitBytes = kBlockBytes;
    std::vector<ChdMetadata>  metadata;
    std::string               ignored;
    ChdGeometry               geometry  = MakeDefaultGeometry (disk.size());
    bool                      isSized   = !disk.empty() && disk.size() % SiderLayout::kBytesASector == 0;



    outChd.clear();

    CBRFEx (isSized, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH), outError = "This disk can't be written as a CHD file because its size is not a multiple of 256.");

    hrLayout = ChdImage::ReadLayout (original, logical, hunkBytes, unitBytes, metadata, ignored);

    if (FAILED (hrLayout) || logical != disk.size() || hunkBytes % unitBytes != 0)
    {
        hunkBytes = ChdImage::kDefaultHunkBytes;
        unitBytes = geometry.sectorBytes;

        metadata.assign (1, ChdImage::MakeGeometry (geometry));
    }

    ChdImage::Write (disk, metadata, hunkBytes, unitBytes, outChd);

Error:
    return hr;
}
