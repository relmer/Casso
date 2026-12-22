#include "Pch.h"

#include "Devices/Disk/Chd/ChdBitReader.h"
#include "Devices/Disk/Chd/FlacDecoder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::Decode
//
//  Frames are read until every sample is filled. Each frame ends on a byte
//  boundary with a CRC-16, which is skipped: the CHD hunk's CRC covers
//  the samples.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FlacDecoder::Decode (std::span<const Byte> in, int channels, std::span<int16_t> outSamples)
{
    constexpr int  kFooterBits = 16;



    HRESULT       hr       = S_OK;
    ChdBitReader  reader (in);
    size_t        frames   = (channels > 0) ? outSamples.size() / (size_t) channels : 0;
    size_t        written  = 0;
    bool          isRead   = false;
    bool          isShaped = channels > 0 && outSamples.size() % (size_t) channels == 0;



    CBRAEx (isShaped, E_INVALIDARG);

    while (written < frames)
    {
        FrameHeader           header;
        std::vector<Channel>  decoded;
        int                   frameChannels = 0;
        size_t                take          = 0;

        hr = ReadFrameHeader (reader, header);
        CHR (hr);

        frameChannels = (header.assignment < kLeftSide) ? header.assignment + 1 : kStereo;
        CBREx (frameChannels == channels, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        decoded.resize ((size_t) channels);

        for (int c = 0; c < channels; c++)
        {
            //  The side channel of a stereo pair has one bit more.
            bool  isSide = (header.assignment == kLeftSide && c == 1) || (header.assignment == kSideRight && c == 0) || (header.assignment == kMidSide && c == 1);

            hr = ReadSubframe (reader, header.blockSize, header.sampleBits + (isSide ? 1 : 0), decoded[(size_t) c]);
            CHR (hr);
        }

        Decorrelate (header.assignment, decoded);

        reader.AlignToByte();
        reader.Skip (kFooterBits);

        take = std::min<size_t> (header.blockSize, frames - written);

        for (size_t i = 0; i < take; i++)
        {
            for (int c = 0; c < channels; c++)
            {
                outSamples[(written + i) * (size_t) channels + (size_t) c] = (int16_t) decoded[(size_t) c][i];
            }
        }

        written += take;
    }

    isRead = !reader.HasOverrun();
    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::ReadFrameHeader
//
//  The sync code and blocking strategy, the block size, sample rate, channel
//  and sample size codes, the frame or sample number, the block size and
//  sample rate when they follow, and a CRC-8, which is skipped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FlacDecoder::ReadFrameHeader (ChdBitReader & reader, FrameHeader & outHeader)
{
    constexpr uint32_t  kSync            = 0x3FFE;
    constexpr int       kSyncBits        = 14;
    constexpr int       kCodeBits        = 4;
    constexpr int       kSizeCodeBits    = 3;
    constexpr int       kByteBits        = 8;
    constexpr int       kWordBits        = 16;
    constexpr uint32_t  kBlock192        = 1;
    constexpr uint32_t  kBlock576First   = 2;
    constexpr uint32_t  kBlock576Last    = 5;
    constexpr uint32_t  kBlock8Bit       = 6;
    constexpr uint32_t  kBlock16Bit      = 7;
    constexpr uint32_t  kBlock192Size    = 192;
    constexpr uint32_t  kBlock576Size    = 576;
    constexpr uint32_t  kBlock256Size    = 256;
    constexpr uint32_t  kBlock256First   = 8;
    constexpr uint32_t  kRate8Bit        = 12;
    constexpr uint32_t  kRate16BitFirst  = 13;
    constexpr uint32_t  kRate16BitLast   = 14;
    constexpr uint32_t  kRateInvalid     = 15;
    constexpr uint32_t  kSize16          = 4;
    constexpr uint32_t  kSizeFromInfo    = 0;
    constexpr int       kMaxAssignment   = kMidSide;



    HRESULT   hr        = S_OK;
    uint32_t  sync      = reader.Read (kSyncBits);
    uint32_t  reserved  = 0;
    uint32_t  blockCode = 0;
    uint32_t  rateCode  = 0;
    uint32_t  sizeCode  = 0;



    outHeader = {};

    CBREx (sync == kSync, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    reserved = reader.Read (1);
    reader.Skip (1);

    blockCode            = reader.Read (kCodeBits);
    rateCode             = reader.Read (kCodeBits);
    outHeader.assignment = (int) reader.Read (kCodeBits);
    sizeCode             = reader.Read (kSizeCodeBits);
    reserved            |= reader.Read (1);

    CBREx (reserved == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (blockCode != 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (rateCode != kRateInvalid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (outHeader.assignment <= kMaxAssignment, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (sizeCode == kSize16 || sizeCode == kSizeFromInfo, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outHeader.sampleBits = kSampleBits;

    hr = SkipCodedNumber (reader);
    CHR (hr);

    if (blockCode == kBlock192)
    {
        outHeader.blockSize = kBlock192Size;
    }
    else if (blockCode >= kBlock576First && blockCode <= kBlock576Last)
    {
        outHeader.blockSize = kBlock576Size << (blockCode - kBlock576First);
    }
    else if (blockCode == kBlock8Bit)
    {
        outHeader.blockSize = reader.Read (kByteBits) + 1;
    }
    else if (blockCode == kBlock16Bit)
    {
        outHeader.blockSize = reader.Read (kWordBits) + 1;
    }
    else
    {
        outHeader.blockSize = kBlock256Size << (blockCode - kBlock256First);
    }

    if (rateCode == kRate8Bit)
    {
        reader.Skip (kByteBits);
    }
    else if (rateCode >= kRate16BitFirst && rateCode <= kRate16BitLast)
    {
        reader.Skip (kWordBits);
    }

    reader.Skip (kByteBits);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::SkipCodedNumber
//
//  UTF-8's coding of a number: the first byte's leading ones are the count
//  of bytes, and each byte after it starts 10.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FlacDecoder::SkipCodedNumber (ChdBitReader & reader)
{
    constexpr int       kByteBits        = 8;
    constexpr int       kMaxBytes        = 7;
    constexpr uint32_t  kContinuation    = 0x80;
    constexpr uint32_t  kContinuationTop = 0xC0;
    constexpr uint32_t  kTopBit          = 0x80;



    HRESULT   hr      = S_OK;
    uint32_t  first   = reader.Read (kByteBits);
    int       count   = 0;



    while (count < kByteBits && (first & (kTopBit >> count)) != 0)
    {
        count++;
    }

    CBREx (count != 1 && count <= kMaxBytes, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (int i = 1; i < count; i++)
    {
        uint32_t  next = reader.Read (kByteBits);

        CBREx ((next & kContinuationTop) == kContinuation, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::ReadSubframe
//
//  A zero bit, the type, and the wasted-bits flag with its unary count. The
//  samples are decoded at the sample size less the wasted bits, then
//  shifted up by them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FlacDecoder::ReadSubframe (ChdBitReader & reader, uint32_t blockSize, int sampleBits, Channel & outSamples)
{
    constexpr int       kTypeBits      = 6;
    constexpr uint32_t  kConstant      = 0;
    constexpr uint32_t  kVerbatim      = 1;
    constexpr uint32_t  kFixedFirst    = 8;
    constexpr uint32_t  kFixedLast     = 12;
    constexpr uint32_t  kLpcFirst      = 32;



    HRESULT   hr      = S_OK;
    uint32_t  pad     = reader.Read (1);
    uint32_t  type    = reader.Read (kTypeBits);
    int       wasted  = 0;
    int       bits    = sampleBits;



    outSamples.assign (blockSize, 0);

    CBREx (pad == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (reader.Read (1) != 0)
    {
        wasted = (int) ReadUnary (reader) + 1;
        bits  -= wasted;
    }

    CBREx (bits > 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (type == kConstant)
    {
        std::fill (outSamples.begin(), outSamples.end(), ReadSigned (reader, bits));
    }
    else if (type == kVerbatim)
    {
        for (int32_t & sample : outSamples)
        {
            sample = ReadSigned (reader, bits);
        }
    }
    else if (type >= kFixedFirst && type <= kFixedLast)
    {
        hr = ReadFixed (reader, (int) (type - kFixedFirst), bits, outSamples);
        CHR (hr);
    }
    else if (type >= kLpcFirst)
    {
        hr = ReadLpc (reader, (int) (type - kLpcFirst) + 1, bits, outSamples);
        CHR (hr);
    }
    else
    {
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

    if (wasted > 0)
    {
        for (int32_t & sample : outSamples)
        {
            sample = (int32_t) ((uint32_t) sample << wasted);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::ReadFixed
//
//  Warm-up samples, then each sample is its residual plus the fixed
//  polynomial of the order over the samples before it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FlacDecoder::ReadFixed (ChdBitReader & reader, int order, int sampleBits, Channel & ioSamples)
{
    constexpr int  kOrder1 = 1;
    constexpr int  kOrder2 = 2;
    constexpr int  kOrder3 = 3;
    constexpr int  kOrder4 = 4;



    HRESULT               hr       = S_OK;
    std::vector<int32_t>  residual;
    bool                  isFit    = (size_t) order <= ioSamples.size();



    CBREx (isFit, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (int i = 0; i < order; i++)
    {
        ioSamples[(size_t) i] = ReadSigned (reader, sampleBits);
    }

    hr = ReadResidual (reader, order, ioSamples, residual);
    CHR (hr);

    for (size_t i = (size_t) order; i < ioSamples.size(); i++)
    {
        int64_t  s1         = (order >= kOrder1) ? ioSamples[i - 1] : 0;
        int64_t  s2         = (order >= kOrder2) ? ioSamples[i - 2] : 0;
        int64_t  s3         = (order >= kOrder3) ? ioSamples[i - 3] : 0;
        int64_t  s4         = (order >= kOrder4) ? ioSamples[i - 4] : 0;
        int64_t  prediction = 0;

        switch (order)
        {
            case kOrder1:  prediction = s1;                                break;
            case kOrder2:  prediction = 2 * s1 - s2;                       break;
            case kOrder3:  prediction = 3 * s1 - 3 * s2 + s3;              break;
            case kOrder4:  prediction = 4 * s1 - 6 * s2 + 4 * s3 - s4;     break;
            default:       prediction = 0;                                 break;
        }

        ioSamples[i] = (int32_t) (prediction + residual[i - (size_t) order]);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::ReadLpc
//
//  Warm-up samples, the coefficients' precision and shift, the quantized
//  coefficients, then each sample is its residual plus the coefficients'
//  sum over the samples before it, shifted down.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FlacDecoder::ReadLpc (ChdBitReader & reader, int order, int sampleBits, Channel & ioSamples)
{
    constexpr int       kPrecisionBits = 4;
    constexpr int       kShiftBits     = 5;
    constexpr uint32_t  kBadPrecision  = 15;



    HRESULT               hr           = S_OK;
    std::vector<int32_t>  coefficients;
    std::vector<int32_t>  residual;
    uint32_t              precision    = 0;
    int32_t               shift        = 0;
    bool                  isFit        = (size_t) order <= ioSamples.size();



    CBREx (isFit, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (int i = 0; i < order; i++)
    {
        ioSamples[(size_t) i] = ReadSigned (reader, sampleBits);
    }

    precision = reader.Read (kPrecisionBits);
    CBREx (precision != kBadPrecision, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    shift = ReadSigned (reader, kShiftBits);
    CBREx (shift >= 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    coefficients.resize ((size_t) order);

    for (int32_t & coefficient : coefficients)
    {
        coefficient = ReadSigned (reader, (int) precision + 1);
    }

    hr = ReadResidual (reader, order, ioSamples, residual);
    CHR (hr);

    for (size_t i = (size_t) order; i < ioSamples.size(); i++)
    {
        int64_t  sum = 0;

        for (size_t j = 0; j < (size_t) order; j++)
        {
            sum += (int64_t) coefficients[j] * ioSamples[i - 1 - j];
        }

        ioSamples[i] = (int32_t) ((sum >> shift) + residual[i - (size_t) order]);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::ReadResidual
//
//  The coding method picks 4-bit or 5-bit Rice parameters. The block is cut
//  into 2^order partitions, the first shorter by the predictor's order. A
//  parameter of all ones is an escape: a 5-bit size and raw signed values.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FlacDecoder::ReadResidual (ChdBitReader & reader, int order, Channel & ioSamples, std::vector<int32_t> & outResidual)
{
    constexpr int       kMethodBits     = 2;
    constexpr uint32_t  kRice4          = 0;
    constexpr uint32_t  kRice5          = 1;
    constexpr int       kParamBits4     = 4;
    constexpr int       kParamBits5     = 5;
    constexpr int       kOrderBits      = 4;
    constexpr int       kEscapeSizeBits = 5;



    HRESULT   hr         = S_OK;
    uint32_t  method     = reader.Read (kMethodBits);
    int       paramBits  = (method == kRice5) ? kParamBits5 : kParamBits4;
    uint32_t  escape     = (1u << paramBits) - 1;
    uint32_t  partitions = 0;
    size_t    blockSize  = ioSamples.size();
    size_t    perPart    = 0;
    bool      isRead     = false;



    outResidual.clear();

    CBREx (method == kRice4 || method == kRice5, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    partitions = 1u << reader.Read (kOrderBits);
    perPart    = blockSize / partitions;

    CBREx (perPart * partitions == blockSize && perPart >= (size_t) order, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outResidual.reserve (blockSize - (size_t) order);

    for (uint32_t p = 0; p < partitions; p++)
    {
        uint32_t  parameter = reader.Read (paramBits);
        size_t    count     = (p == 0) ? perPart - (size_t) order : perPart;
        int       rawBits   = 0;

        if (parameter == escape)
        {
            rawBits = (int) reader.Read (kEscapeSizeBits);

            for (size_t i = 0; i < count; i++)
            {
                outResidual.push_back ((rawBits == 0) ? 0 : ReadSigned (reader, rawBits));
            }

            continue;
        }

        for (size_t i = 0; i < count; i++)
        {
            uint32_t  quotient = ReadUnary (reader);
            uint32_t  value    = (quotient << parameter) | reader.Read ((int) parameter);

            outResidual.push_back ((int32_t) (value >> 1) ^ -(int32_t) (value & 1));
        }

        isRead = !reader.HasOverrun();
        CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::Decorrelate
//
//  Left and side, side and right, or mid and side back to left and right.
//
////////////////////////////////////////////////////////////////////////////////

void FlacDecoder::Decorrelate (int assignment, std::vector<Channel> & ioChannels)
{
    Channel  & first  = ioChannels[0];
    Channel  & second = ioChannels[ioChannels.size() > 1 ? 1 : 0];



    if (assignment < kLeftSide)
    {
        return;
    }

    for (size_t i = 0; i < first.size(); i++)
    {
        int32_t  a = first[i];
        int32_t  b = second[i];

        if (assignment == kLeftSide)
        {
            second[i] = a - b;
        }
        else if (assignment == kSideRight)
        {
            first[i] = a + b;
        }
        else
        {
            int32_t  mid = (int32_t) ((uint32_t) a << 1) | (b & 1);

            first[i]  = (mid + b) >> 1;
            second[i] = (mid - b) >> 1;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::ReadSigned
//
//  A two's complement value of `bits` bits.
//
////////////////////////////////////////////////////////////////////////////////

int32_t FlacDecoder::ReadSigned (ChdBitReader & reader, int bits)
{
    constexpr int  kWordBits = 32;



    uint32_t  value = reader.Read (bits);
    int       shift = kWordBits - bits;



    return (shift > 0) ? (int32_t) (value << shift) >> shift : (int32_t) value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlacDecoder::ReadUnary
//
//  The count of zero bits before a one. A run past the end of the input
//  stops there, so damage can't loop forever.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t FlacDecoder::ReadUnary (ChdBitReader & reader)
{
    constexpr int  kChunkBits = 16;



    uint32_t  count = 0;



    while (!reader.HasOverrun())
    {
        uint32_t  chunk = reader.Peek (kChunkBits);

        if (chunk == 0)
        {
            count += kChunkBits;
            reader.Skip (kChunkBits);
            continue;
        }

        while ((chunk & (1u << (kChunkBits - 1))) == 0)
        {
            chunk <<= 1;
            count++;
            reader.Skip (1);
        }

        reader.Skip (1);
        break;
    }

    return count;
}
