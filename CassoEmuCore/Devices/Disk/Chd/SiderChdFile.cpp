#include "Pch.h"

#include "Devices/Disk/Chd/ChdImage.h"
#include "Devices/Disk/Chd/SiderChdFile.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/SiderLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderChdFile::IsChdExtension
//
////////////////////////////////////////////////////////////////////////////////

bool SiderChdFile::IsChdExtension (const std::string & path)
{
    static constexpr std::string_view  kExtension = ".chd";



    return path.size() > kExtension.size() && _stricmp (path.c_str() + path.size() - kExtension.size(), kExtension.data()) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderChdFile::Unpack
//
//  The size and geometry are checked from the header and metadata before a
//  hunk is decoded, so a CHD file of another drive is declined at once.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderChdFile::Unpack (std::span<const Byte> chd, std::vector<Byte> & outDrive, std::string & outError)
{
    HRESULT                   hr          = S_OK;
    uint64_t                  logical     = 0;
    uint32_t                  hunkBytes   = 0;
    uint32_t                  unitBytes   = 0;
    std::vector<ChdMetadata>  metadata;
    ChdGeometry               geometry;
    bool                      isSized     = false;
    bool                      hasGeometry = false;
    bool                      isGeometry  = false;
    bool                      isDrive     = false;



    outDrive.clear();

    hr = ChdImage::ReadLayout (chd, logical, hunkBytes, unitBytes, metadata, outError);
    CHR (hr);

    isSized = SiderLayout::IsDriveSize (logical);
    CBRFEx (isSized, HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME), outError = kNotSider);

    hasGeometry = ChdImage::TryGetGeometry (metadata, geometry);
    isGeometry  = geometry.cylinders == SiderLayout::kCylinders && geometry.heads == SiderLayout::GetDriveHeads (logical) &&
                  geometry.sectors == SiderLayout::kSectorsATrack && geometry.sectorBytes == SiderLayout::kBytesASector;

    CBRFEx (!hasGeometry || isGeometry, HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME), outError = kNotSider);

    hr = ChdImage::Read (chd, outDrive, metadata, outError);
    CHR (hr);

    BAIL_OUT_IF (hasGeometry, S_OK);

    {
        MemoryBlockStore  store (outDrive);

        hr = SiderLayout::IsDrive (store, isDrive);
        CHRF (hr, outError = kNotSider);
    }

    CBRFEx (isDrive, HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME), outError = kNotSider);

Error:
    if (FAILED (hr))
    {
        outDrive.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SiderChdFile::Pack
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderChdFile::Pack (std::span<const Byte> original, std::span<const Byte> drive, std::vector<Byte> & outChd, std::string & outError)
{
    HRESULT                   hr        = S_OK;
    HRESULT                   hrLayout  = S_OK;
    uint64_t                  logical   = 0;
    uint32_t                  hunkBytes = ChdImage::kDefaultHunkBytes;
    uint32_t                  unitBytes = SiderLayout::kBytesASector;
    std::vector<ChdMetadata>  metadata;
    std::string               ignored;
    ChdGeometry               geometry;
    bool                      isSized   = SiderLayout::IsDriveSize (drive.size());



    outChd.clear();

    CBRFEx (isSized, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH), outError = kNotSider);

    hrLayout = ChdImage::ReadLayout (original, logical, hunkBytes, unitBytes, metadata, ignored);

    if (FAILED (hrLayout) || logical != drive.size())
    {
        hunkBytes            = ChdImage::kDefaultHunkBytes;
        unitBytes            = SiderLayout::kBytesASector;
        geometry.cylinders   = SiderLayout::kCylinders;
        geometry.heads       = SiderLayout::GetDriveHeads (drive.size());
        geometry.sectors     = SiderLayout::kSectorsATrack;
        geometry.sectorBytes = SiderLayout::kBytesASector;

        metadata.assign (1, ChdImage::MakeGeometry (geometry));
    }

    ChdImage::Write (drive, metadata, hunkBytes, unitBytes, outChd);

Error:
    return hr;
}
