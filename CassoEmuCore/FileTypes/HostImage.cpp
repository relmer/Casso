#include "Pch.h"

#include "FileTypes/HostImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::Matches
//
////////////////////////////////////////////////////////////////////////////////

bool HostImage::Matches (const FileFacts & facts, std::span<const Byte> bytes)
{
    UNREFERENCED_PARAMETER (facts);

    return IsStarting (bytes, kPngSignature) || IsStarting (bytes, kJpegSignature) || IsGif (bytes) || IsBmp (bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::Decode
//
//  COM is set up for WIC on a thread where it isn't. DecodePixels releases
//  every WIC object before COM is shut down again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HostImage::Decode (std::span<const Byte> bytes, const FileFacts & facts, const DecodeOptions & options, DecodedFile & outFile, std::wstring & outError)
{
    HRESULT  hr    = S_OK;
    HRESULT  hrCom = ::CoInitializeEx (nullptr, COINIT_MULTITHREADED);



    UNREFERENCED_PARAMETER (facts);
    UNREFERENCED_PARAMETER (options);

    hr = DecodePixels (bytes, outFile);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        outError = L"The picture doesn't decode.";
    }

    if (SUCCEEDED (hrCom))
    {
        ::CoUninitialize();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::IsStarting
//
////////////////////////////////////////////////////////////////////////////////

bool HostImage::IsStarting (std::span<const Byte> bytes, std::span<const Byte> prefix)
{
    return bytes.size() >= prefix.size() && std::equal (prefix.begin(), prefix.end(), bytes.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::IsGif
//
//  GIF87a or GIF89a.
//
////////////////////////////////////////////////////////////////////////////////

bool HostImage::IsGif (std::span<const Byte> bytes)
{
    static constexpr Byte  kGif87[] = { 'G', 'I', 'F', '8', '7', 'a' };
    static constexpr Byte  kGif89[] = { 'G', 'I', 'F', '8', '9', 'a' };



    return IsStarting (bytes, kGif87) || IsStarting (bytes, kGif89);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::IsBmp
//
//  "BM" alone is too common a start, so the size of the header after the
//  14-byte file header must be one that a BMP version writes.
//
////////////////////////////////////////////////////////////////////////////////

bool HostImage::IsBmp (std::span<const Byte> bytes)
{
    static constexpr uint32_t  kInfoSizes[] = { 12, 40, 52, 56, 64, 108, 124 };
    uint32_t                   infoSize     = 0;



    if (bytes.size() < kBmpMinBytes || bytes[0] != 'B' || bytes[1] != 'M')
    {
        return false;
    }

    infoSize = (uint32_t) bytes[kBmpInfoSizeAt]
             | ((uint32_t) bytes[kBmpInfoSizeAt + 1] << 8)
             | ((uint32_t) bytes[kBmpInfoSizeAt + 2] << 16)
             | ((uint32_t) bytes[kBmpInfoSizeAt + 3] << 24);

    return std::find (std::begin (kInfoSizes), std::end (kInfoSizes), infoSize) != std::end (kInfoSizes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::DecodePixels
//
//  An animated GIF is decoded as each of its frames; any other picture as
//  its first frame.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HostImage::DecodePixels (std::span<const Byte> bytes, DecodedFile & outFile)
{
    HRESULT                         hr        = S_OK;
    ComPtr<IWICImagingFactory>      factory;
    ComPtr<IWICStream>              stream;
    ComPtr<IWICBitmapDecoder>       decoder;
    GUID                            container = GUID_NULL;
    UINT                            frames    = 0;
    bool                            hasBytes  = !bytes.empty();
    bool                            animated  = false;



    CBREx (hasBytes, E_INVALIDARG);

    hr = CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&factory));
    CHR (hr);

    hr = factory->CreateStream (&stream);
    CHR (hr);

    hr = stream->InitializeFromMemory (const_cast<BYTE *> (bytes.data()), (DWORD) bytes.size());
    CHR (hr);

    hr = factory->CreateDecoderFromStream (stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder);
    CHR (hr);

    hr = decoder->GetContainerFormat (&container);
    CHR (hr);

    //  A format with one frame may not report a count at all.
    hr       = decoder->GetFrameCount (&frames);
    animated = SUCCEEDED (hr) && frames > 1 && container == GUID_ContainerFormatGif;

    hr = animated ? DecodeGifFrames (decoder.Get(), frames, outFile) : DecodeFirstFrame (decoder.Get(), outFile);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::DecodeFirstFrame
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HostImage::DecodeFirstFrame (IWICBitmapDecoder * decoder, DecodedFile & outFile)
{
    HRESULT                         hr     = S_OK;
    ComPtr<IWICBitmapFrameDecode>   frame;
    UINT                            width  = 0;
    UINT                            height = 0;



    hr = decoder->GetFrame (0, &frame);
    CHR (hr);

    hr = ReadPixels (frame.Get(), outFile.bgra, width, height);
    CHR (hr);

    FlattenOntoWhite (outFile.bgra);

    outFile.kind   = DecodedFile::Kind::Picture;
    outFile.width  = (int) width;
    outFile.height = (int) height;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::DecodeGifFrames
//
//  Each frame is drawn over the picture so far at its place in the logical
//  screen, and then disposed of as its graphic control extension specifies:
//  left in place, cleared to transparent, or replaced by the picture as it
//  was before the frame. Frames stop at kMaxAnimationPixels, with a note.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HostImage::DecodeGifFrames (IWICBitmapDecoder * decoder, UINT frameCount, DecodedFile & outFile)
{
    HRESULT                            hr         = S_OK;
    ComPtr<IWICMetadataQueryReader>    screen;
    ComPtr<IWICBitmapFrameDecode>      frame;
    std::vector<uint32_t>              canvas;
    std::vector<uint32_t>              previous;
    std::vector<uint32_t>              pixels;
    GifFrameFacts                      facts;
    UINT                               width      = 0;
    UINT                               height     = 0;
    UINT                               frameW     = 0;
    UINT                               frameH     = 0;
    UINT                               index      = 0;
    size_t                             budget     = 0;
    bool                               sized      = false;



    hr = decoder->GetMetadataQueryReader (&screen);
    CHR (hr);

    width  = ReadMetadataWord (screen.Get(), L"/logscrdesc/Width");
    height = ReadMetadataWord (screen.Get(), L"/logscrdesc/Height");
    sized  = width > 0 && height > 0 && width <= kMaxSide && height <= kMaxSide;
    CBREx (sized, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    canvas.assign ((size_t) width * height, 0);
    budget = std::max<size_t> (1, kMaxAnimationPixels / canvas.size());

    for (index = 0; index < frameCount && index < budget; index++)
    {
        hr = decoder->GetFrame (index, &frame);
        CHR (hr);

        hr = ReadGifFrameFacts (frame.Get(), facts);
        CHR (hr);

        hr = ReadPixels (frame.Get(), pixels, frameW, frameH);
        CHR (hr);

        if (facts.disposal == kDisposeToPrevious)
        {
            previous = canvas;
        }

        DrawOver (pixels, frameW, frameH, facts.left, facts.top, canvas, width, height);

        outFile.frames.push_back (PictureFrame { canvas, facts.delayMs });
        FlattenOntoWhite (outFile.frames.back().bgra);

        if (facts.disposal == kDisposeToBackground)
        {
            ClearRect (facts.left, facts.top, frameW, frameH, canvas, width, height);
        }
        else if (facts.disposal == kDisposeToPrevious)
        {
            canvas = previous;
        }
    }

    if (index < frameCount)
    {
        outFile.notes.push_back (std::format (L"Only the first {} of the picture's {} frames are shown.", index, frameCount));
    }

    outFile.kind   = DecodedFile::Kind::Picture;
    outFile.width  = (int) width;
    outFile.height = (int) height;
    outFile.bgra   = outFile.frames.front().bgra;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::ReadPixels
//
//  A frame converted to premultiplied BGRA. Read little-endian, each pixel's
//  four bytes are its 0xAARRGGBB value.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HostImage::ReadPixels (IWICBitmapFrameDecode * frame, std::vector<uint32_t> & outPixels, UINT & outWidth, UINT & outHeight)
{
    HRESULT                    hr        = S_OK;
    ComPtr<IWICBitmapSource>   converted;
    bool                       sized     = false;



    hr = WICConvertBitmapSource (GUID_WICPixelFormat32bppPBGRA, frame, &converted);
    CHR (hr);

    hr = converted->GetSize (&outWidth, &outHeight);
    CHR (hr);

    sized = outWidth > 0 && outHeight > 0 && outWidth <= kMaxSide && outHeight <= kMaxSide;
    CBREx (sized, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outPixels.assign ((size_t) outWidth * outHeight, 0);

    hr = converted->CopyPixels (nullptr, outWidth * sizeof (uint32_t), (UINT) (outPixels.size() * sizeof (uint32_t)), (BYTE *) outPixels.data());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::ReadGifFrameFacts
//
//  A frame's place from its image descriptor, and its delay, in hundredths
//  of a second, and disposal from its graphic control extension. A frame
//  with no extension is shown for no time and left in place.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HostImage::ReadGifFrameFacts (IWICBitmapFrameDecode * frame, GifFrameFacts & outFacts)
{
    HRESULT                            hr     = S_OK;
    ComPtr<IWICMetadataQueryReader>    reader;



    outFacts = GifFrameFacts();

    hr = frame->GetMetadataQueryReader (&reader);
    CHR (hr);

    outFacts.left     = ReadMetadataWord (reader.Get(), L"/imgdesc/Left");
    outFacts.top      = ReadMetadataWord (reader.Get(), L"/imgdesc/Top");
    outFacts.delayMs  = (int) ReadMetadataWord (reader.Get(), L"/grctlext/Delay") * kMsPerDelayUnit;
    outFacts.disposal = ReadMetadataWord (reader.Get(), L"/grctlext/Disposal");

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::ReadMetadataWord
//
//  A byte or word value of a WIC metadata query, 0 for one that is missing.
//
////////////////////////////////////////////////////////////////////////////////

UINT HostImage::ReadMetadataWord (IWICMetadataQueryReader * reader, LPCWSTR query)
{
    PROPVARIANT  value  = {};
    UINT         result = 0;
    HRESULT      hr     = S_OK;



    PropVariantInit (&value);

    hr = reader->GetMetadataByName (query, &value);

    if (SUCCEEDED (hr) && value.vt == VT_UI2)
    {
        result = value.uiVal;
    }
    else if (SUCCEEDED (hr) && value.vt == VT_UI1)
    {
        result = value.bVal;
    }

    PropVariantClear (&value);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::DrawOver
//
//  Premultiplied pixels over the canvas at (left, top), cut at its edges.
//
////////////////////////////////////////////////////////////////////////////////

void HostImage::DrawOver (const std::vector<uint32_t> & pixels, UINT width, UINT height, UINT left, UINT top, std::vector<uint32_t> & canvas, UINT canvasW, UINT canvasH)
{
    for (UINT y = 0; y < height && top + y < canvasH; y++)
    {
        for (UINT x = 0; x < width && left + x < canvasW; x++)
        {
            uint32_t    source = pixels[(size_t) y * width + x];
            uint32_t  & target = canvas[(size_t) (top + y) * canvasW + left + x];

            target = BlendOver (source, target);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::BlendOver
//
//  One premultiplied pixel over another: each channel, alpha included, is
//  the top's plus the bottom's scaled by 255 minus the top's alpha.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t HostImage::BlendOver (uint32_t top, uint32_t bottom)
{
    constexpr uint32_t  kChannelMax = 0xFF;
    uint32_t            clear       = kChannelMax - (top >> 24);
    uint32_t            result      = 0;



    for (int shift = 0; shift < 32; shift += 8)
    {
        uint32_t  channel = ((top >> shift) & kChannelMax) + (((bottom >> shift) & kChannelMax) * clear + kChannelMax / 2) / kChannelMax;

        result |= std::min (channel, kChannelMax) << shift;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::ClearRect
//
////////////////////////////////////////////////////////////////////////////////

void HostImage::ClearRect (UINT left, UINT top, UINT width, UINT height, std::vector<uint32_t> & canvas, UINT canvasW, UINT canvasH)
{
    for (UINT y = top; y < top + height && y < canvasH; y++)
    {
        for (UINT x = left; x < left + width && x < canvasW; x++)
        {
            canvas[(size_t) y * canvasW + x] = 0;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostImage::FlattenOntoWhite
//
//  Premultiplied channels over white: each channel is increased by 255 minus
//  the pixel's alpha, and every pixel becomes opaque.
//
////////////////////////////////////////////////////////////////////////////////

void HostImage::FlattenOntoWhite (std::vector<uint32_t> & pixels)
{
    constexpr uint32_t  kChannelMax = 0xFF;
    constexpr uint32_t  kOpaque     = 0xFF000000u;



    for (uint32_t & pixel : pixels)
    {
        uint32_t  clear = kChannelMax - (pixel >> 24);
        uint32_t  red   = std::min (kChannelMax, ((pixel >> 16) & kChannelMax) + clear);
        uint32_t  green = std::min (kChannelMax, ((pixel >> 8)  & kChannelMax) + clear);
        uint32_t  blue  = std::min (kChannelMax, (pixel         & kChannelMax) + clear);

        pixel = kOpaque | (red << 16) | (green << 8) | blue;
    }
}
