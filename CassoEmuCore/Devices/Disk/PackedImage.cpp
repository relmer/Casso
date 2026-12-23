#include "Pch.h"

#include "Devices/Disk/PackedImage.h"

#include "Core/StateHash.h"
#include "Debugger/Reverse/SnapshotCompressor.h"





//  The same algorithm the rest of a machine state file is packed with.
static constexpr DWORD  s_kAlgorithm = COMPRESS_ALGORITHM_MSZIP;





////////////////////////////////////////////////////////////////////////////////
//
//  PackedImage::Pack
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PackedImage::Pack (std::span<const Byte> image, std::shared_ptr<const PackedImage> & outPacked)
{
    HRESULT                       hr         = S_OK;
    std::shared_ptr<PackedImage>  packed     = std::make_shared<PackedImage>();
    SnapshotCompressor            compressor (s_kAlgorithm);
    bool                          fits       = image.size() <= kMaxImageBytes;



    outPacked.reset();

    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_FILE_TOO_LARGE));

    hr = compressor.Compress (image.data(), image.size(), packed->packed);
    CHR (hr);

    packed->imageBytes = image.size();
    packed->hash       = StateHash::Hash (packed->packed.data(), packed->packed.size());
    outPacked          = std::move (packed);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PackedImage::Unpack
//
//  A stream that doesn't unpack to exactly the image's size fails with
//  ERROR_INVALID_DATA.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PackedImage::Unpack (std::vector<Byte> & outImage) const
{
    HRESULT             hr         = S_OK;
    SnapshotCompressor  compressor (s_kAlgorithm);
    bool                fits       = imageBytes <= kMaxImageBytes;



    outImage.clear();

    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = compressor.Decompress (packed.data(), packed.size(), static_cast<size_t> (imageBytes), outImage);
    CHR (hr);

Error:
    return hr;
}
