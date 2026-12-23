#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PackedImage
//
//  A disk image compressed for a machine state file: the image's size, the
//  packed bytes, and a hash of the packed bytes. Shared and never changed, so
//  a drive's image that hasn't changed isn't packed again for the next save.
//
////////////////////////////////////////////////////////////////////////////////

struct PackedImage
{
    //  A larger image isn't saved, and a stream with a larger size isn't
    //  unpacked, so a damaged size can't request gigabytes.
    static constexpr uint64_t  kMaxImageBytes = 512ull * 1024 * 1024;

    uint64_t           imageBytes = 0;
    uint64_t           hash       = 0;
    std::vector<Byte>  packed;

    static HRESULT  Pack   (std::span<const Byte> image, std::shared_ptr<const PackedImage> & outPacked);
    HRESULT         Unpack (std::vector<Byte> & outImage) const;
};
