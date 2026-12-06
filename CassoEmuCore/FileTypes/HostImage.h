#pragma once

#include "Pch.h"

#include "FileTypes/FileFormatTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage
//
//  A GIF, PNG, JPEG or BMP file stored on an Apple disk, found by its header
//  whatever its type and name, and decoded by the Windows Imaging Component.
//  An animated GIF is decoded as each of its frames, and transparent pixels
//  are drawn over white.
//
////////////////////////////////////////////////////////////////////////////////

class HostImage
{
public:
    static bool     Matches (const FileFacts & facts, std::span<const Byte> bytes);
    static HRESULT  Decode  (std::span<const Byte> bytes, const FileFacts & facts, const DecodeOptions & options, DecodedFile & outFile, std::wstring & outError);

    static bool     IsGif   (std::span<const Byte> bytes);

    static constexpr UINT  kMaxSide = 16384;

private:
    static constexpr Byte    kPngSignature[]  = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    static constexpr Byte    kJpegSignature[] = { 0xFF, 0xD8, 0xFF };
    static constexpr size_t  kBmpInfoSizeAt   = 14;
    static constexpr size_t  kBmpMinBytes     = 26;

    static constexpr UINT    kDisposeToBackground = 2;
    static constexpr UINT    kDisposeToPrevious   = 3;
    static constexpr int     kMsPerDelayUnit      = 10;

    struct GifFrameFacts
    {
        UINT  left     = 0;
        UINT  top      = 0;
        int   delayMs  = 0;
        UINT  disposal = 0;
    };

    static bool      IsStarting        (std::span<const Byte> bytes, std::span<const Byte> prefix);
    static bool      IsBmp             (std::span<const Byte> bytes);
    static HRESULT   DecodePixels      (std::span<const Byte> bytes, DecodedFile & outFile);
    static HRESULT   DecodeFirstFrame  (IWICBitmapDecoder * decoder, DecodedFile & outFile);
    static HRESULT   DecodeGifFrames   (IWICBitmapDecoder * decoder, UINT frameCount, DecodedFile & outFile);
    static HRESULT   ReadPixels        (IWICBitmapFrameDecode * frame, std::vector<uint32_t> & outPixels, UINT & outWidth, UINT & outHeight);
    static HRESULT   ReadGifFrameFacts (IWICBitmapFrameDecode * frame, GifFrameFacts & outFacts);
    static UINT      ReadMetadataWord  (IWICMetadataQueryReader * reader, LPCWSTR query);
    static void      DrawOver          (const std::vector<uint32_t> & pixels, UINT width, UINT height, UINT left, UINT top, std::vector<uint32_t> & canvas, UINT canvasW, UINT canvasH);
    static uint32_t  BlendOver         (uint32_t top, uint32_t bottom);
    static void      ClearRect         (UINT left, UINT top, UINT width, UINT height, std::vector<uint32_t> & canvas, UINT canvasW, UINT canvasH);
    static void      FlattenOntoWhite  (std::vector<uint32_t> & pixels);
};
