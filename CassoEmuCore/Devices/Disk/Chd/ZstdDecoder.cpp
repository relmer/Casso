#include "Pch.h"

#include "Devices/Disk/Chd/ZstdDecoder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Frame and block constants, from RFC 8878 section 3.1.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr uint32_t  s_kFrameMagic          = 0xFD2FB528;
static constexpr uint32_t  s_kSkippableMagic      = 0x184D2A50;
static constexpr uint32_t  s_kSkippableMask       = 0xFFFFFFF0;
static constexpr size_t    s_kBlockHeaderBytes    = 3;
static constexpr size_t    s_kChecksumBytes       = 4;
static constexpr size_t    s_kMaxLiterals         = 128 * 1024;
static constexpr int       s_kByteBits            = 8;

static constexpr int       s_kBlockRaw            = 0;
static constexpr int       s_kBlockRle            = 1;
static constexpr int       s_kBlockCompressed     = 2;

static constexpr int       s_kLiteralsRaw         = 0;
static constexpr int       s_kLiteralsRle         = 1;
static constexpr int       s_kLiteralsCompressed  = 2;

static constexpr int       s_kModePredefined      = 0;
static constexpr int       s_kModeRle             = 1;
static constexpr int       s_kModeFse             = 2;
static constexpr int       s_kModeRepeat          = 3;

static constexpr int       s_kHuffmanMaxBits      = 11;
static constexpr int       s_kWeightsMaxLog       = 6;
static constexpr int       s_kMaxWeightSymbol     = 255;

static constexpr int       s_kLiteralLengthMaxLog = 9;
static constexpr int       s_kMatchLengthMaxLog   = 9;
static constexpr int       s_kOffsetMaxLog        = 8;
static constexpr int       s_kLiteralLengthMaxSym = 35;
static constexpr int       s_kMatchLengthMaxSym   = 52;
static constexpr int       s_kOffsetMaxSym        = 31;
static constexpr int       s_kLiteralLengthLog    = 6;
static constexpr int       s_kMatchLengthLog      = 6;
static constexpr int       s_kOffsetLog           = 5;





////////////////////////////////////////////////////////////////////////////////
//
//  The default distributions of RFC 8878 section 3.1.1.3.2.2, and the
//  baselines and extra bits of each length code, from section 3.1.1.3.2.1.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr std::array<int16_t, 36>  s_kLiteralLengthDefault =
{
    4, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 2, 1, 1, 1, 1, 1,
    -1, -1, -1, -1
};

static constexpr std::array<int16_t, 53>  s_kMatchLengthDefault =
{
    1, 4, 3, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1,
    -1, -1, -1, -1, -1
};

static constexpr std::array<int16_t, 29>  s_kOffsetDefault =
{
    1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1
};

static constexpr std::array<uint32_t, 36>  s_kLiteralLengthBase =
{
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
    16, 18, 20, 22, 24, 28, 32, 40, 48, 64, 128, 256, 512, 1024, 2048, 4096,
    8192, 16384, 32768, 65536
};

static constexpr std::array<Byte, 36>  s_kLiteralLengthBits =
{
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    1, 1, 1, 1, 2, 2, 3, 3, 4, 6, 7, 8, 9, 10, 11, 12,
    13, 14, 15, 16
};

static constexpr std::array<uint32_t, 53>  s_kMatchLengthBase =
{
    3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18,
    19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34,
    35, 37, 39, 41, 43, 47, 51, 59, 67, 83, 99, 131, 259, 515, 1027, 2051,
    4099, 8195, 16387, 32771, 65539
};

static constexpr std::array<Byte, 53>  s_kMatchLengthBits =
{
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    1, 1, 1, 1, 2, 2, 3, 3, 4, 4, 5, 7, 8, 9, 10, 11,
    12, 13, 14, 15, 16
};





////////////////////////////////////////////////////////////////////////////////
//
//  GetLittle
//
//  A little-endian number of `count` bytes.
//
////////////////////////////////////////////////////////////////////////////////

static uint64_t GetLittle (std::span<const Byte> bytes, size_t at, size_t count)
{
    uint64_t  value = 0;



    for (size_t i = 0; i < count; i++)
    {
        value |= (uint64_t) bytes[at + i] << (i * s_kByteBits);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::HighBit
//
//  The index of the highest set bit; -1 for 0.
//
////////////////////////////////////////////////////////////////////////////////

int ZstdDecoder::HighBit (uint32_t value)
{
    int  bit = -1;



    while (value != 0)
    {
        bit++;
        value >>= 1;
    }

    return bit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::BackwardBits::Init
//
//  The last byte can't be 0: its highest set bit is the end marker.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::BackwardBits::Init (std::span<const Byte> stream)
{
    HRESULT  hr       = S_OK;
    bool     isMarked = !stream.empty() && stream.back() != 0;



    CBREx (isMarked, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    bytes     = stream;
    remaining = (int64_t) (stream.size() - 1) * s_kByteBits + HighBit (stream.back());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::BackwardBits::Peek
//
//  The next bits, the first of them the highest in the value.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ZstdDecoder::BackwardBits::Peek (int count) const
{
    uint64_t  value = 0;
    int64_t   total = (int64_t) bytes.size() * s_kByteBits;



    for (int i = 0; i < count; i++)
    {
        int64_t   position = remaining - 1 - i;
        uint64_t  bit      = 0;

        if (position >= 0 && position < total)
        {
            bit = (bytes[(size_t) (position / s_kByteBits)] >> (position % s_kByteBits)) & 1;
        }

        value = (value << 1) | bit;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::BackwardBits::Read
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ZstdDecoder::BackwardBits::Read (int count)
{
    uint64_t  value = Peek (count);



    remaining -= count;

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::Decode
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::Decode (std::span<const Byte> in, std::span<Byte> out)
{
    HRESULT  hr      = S_OK;
    size_t   at      = 0;
    size_t   written = 0;
    bool     isFull  = false;



    while (at < in.size())
    {
        hr = DecodeFrame (in, at, out, written);
        CHR (hr);
    }

    isFull = written == out.size();
    CBREx (isFull, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::DecodeFrame
//
//  The magic number, the frame header descriptor, the window descriptor
//  unless the frame is one segment, the dictionary ID, the content size,
//  then blocks until the last, then the checksum when the descriptor has
//  one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::DecodeFrame (std::span<const Byte> in, size_t & ioAt, std::span<Byte> out, size_t & ioWritten)
{
    constexpr int                    kSizeFlagShift   = 6;
    constexpr int                    kSingleShift     = 5;
    constexpr int                    kChecksumShift   = 2;
    constexpr Byte                   kReservedBit     = 0x08;
    constexpr Byte                   kDictionaryMask  = 0x03;
    constexpr std::array<size_t, 4>  kDictionaryBytes = { 0, 1, 2, 4 };
    constexpr uint32_t               kTypeMask        = 3;
    constexpr int                    kSizeShift       = 3;



    HRESULT     hr          = S_OK;
    size_t      at          = ioAt;
    uint32_t    magic       = 0;
    Byte        descriptor  = 0;
    int         sizeFlag    = 0;
    bool        isSingle    = false;
    bool        hasChecksum = false;
    size_t      sizeBytes   = 0;
    uint64_t    dictionary  = 0;
    bool        isLast      = false;
    bool        isIn        = in.size() - at >= sizeof (uint32_t);
    FrameState  state;



    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    magic = (uint32_t) GetLittle (in, at, sizeof (uint32_t));

    if ((magic & s_kSkippableMask) == s_kSkippableMagic)
    {
        isIn = in.size() - at >= 2 * sizeof (uint32_t);
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        sizeBytes = (size_t) GetLittle (in, at + sizeof (uint32_t), sizeof (uint32_t));
        isIn      = sizeBytes <= in.size() - at - 2 * sizeof (uint32_t);
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        ioAt = at + 2 * sizeof (uint32_t) + sizeBytes;
        BAIL_OUT_IF (true, S_OK);
    }

    isIn = magic == s_kFrameMagic && in.size() - at > sizeof (uint32_t);
    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    at        += sizeof (uint32_t);
    descriptor = in[at++];
    sizeFlag   = descriptor >> kSizeFlagShift;
    isSingle   = ((descriptor >> kSingleShift) & 1) != 0;
    hasChecksum = ((descriptor >> kChecksumShift) & 1) != 0;

    CBREx ((descriptor & kReservedBit) == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    sizeBytes = (sizeFlag == 0) ? (isSingle ? 1 : 0) : ((size_t) 1 << sizeFlag);
    isIn      = (isSingle ? 0 : 1) + kDictionaryBytes[descriptor & kDictionaryMask] + sizeBytes <= in.size() - at;
    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    at        += isSingle ? 0 : 1;
    dictionary = GetLittle (in, at, kDictionaryBytes[descriptor & kDictionaryMask]);
    at        += kDictionaryBytes[descriptor & kDictionaryMask] + sizeBytes;

    CBREx (dictionary == 0, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    while (!isLast)
    {
        uint32_t  header = 0;
        int       type   = 0;
        size_t    bytes  = 0;

        isIn = in.size() - at >= s_kBlockHeaderBytes;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        header = (uint32_t) GetLittle (in, at, s_kBlockHeaderBytes);
        isLast = (header & 1) != 0;
        type   = (int) ((header >> 1) & kTypeMask);
        bytes  = header >> kSizeShift;
        at    += s_kBlockHeaderBytes;

        if (type == s_kBlockRaw)
        {
            isIn = bytes <= in.size() - at && bytes <= out.size() - ioWritten;
            CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            std::copy_n (in.begin() + (ptrdiff_t) at, bytes, out.begin() + (ptrdiff_t) ioWritten);
            at        += bytes;
            ioWritten += bytes;
        }
        else if (type == s_kBlockRle)
        {
            isIn = at < in.size() && bytes <= out.size() - ioWritten;
            CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            std::fill_n (out.begin() + (ptrdiff_t) ioWritten, bytes, in[at]);
            at        += 1;
            ioWritten += bytes;
        }
        else
        {
            isIn = type == s_kBlockCompressed && bytes <= in.size() - at;
            CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            hr = DecodeBlock (in.subspan (at, bytes), state, out, ioWritten);
            CHR (hr);

            at += bytes;
        }
    }

    if (hasChecksum)
    {
        isIn = in.size() - at >= s_kChecksumBytes;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        at += s_kChecksumBytes;
    }

    ioAt = at;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::DecodeBlock
//
//  The literals section, then the sequences section, then each sequence
//  applied to the literals.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::DecodeBlock (std::span<const Byte> block, FrameState & state, std::span<Byte> out, size_t & ioWritten)
{
    HRESULT                hr   = S_OK;
    size_t                 used = 0;
    std::vector<Byte>      literals;
    std::vector<Sequence>  sequences;



    hr = ReadLiterals (block, state, used, literals);
    CHR (hr);

    hr = ReadSequences (block.subspan (used), state, sequences);
    CHR (hr);

    hr = ExecuteSequences (sequences, literals, state, out, ioWritten);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::ReadLiterals
//
//  The header's first byte has the type in bits 0-1 and the size format in
//  bits 2-3. Raw and RLE literals have a 5-, 12- or 20-bit size. Compressed
//  literals have a regenerated and a compressed size of 10, 14 or 18 bits,
//  one stream for format 0 and four for the rest, the four after a jump
//  table of three 16-bit sizes. A treeless block reuses the last table.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::ReadLiterals (std::span<const Byte> block, FrameState & state, size_t & outUsed, std::vector<Byte> & outLiterals)
{
    constexpr int                    kTypeMask     = 3;
    constexpr int                    kFormatShift  = 2;
    constexpr int                    kSizeShift    = 4;
    constexpr int                    kShortShift   = 3;
    constexpr size_t                 kJumpBytes    = 6;
    constexpr size_t                 kStreams      = 4;
    constexpr std::array<size_t, 4>  kHeaderBytes  = { 3, 3, 4, 5 };
    constexpr std::array<int, 4>     kSizeBits     = { 10, 10, 14, 18 };



    HRESULT                hr         = S_OK;
    int                    type       = 0;
    int                    format     = 0;
    size_t                 header     = 0;
    size_t                 regenerate = 0;
    size_t                 compressed = 0;
    size_t                 treeBytes  = 0;
    uint64_t               value      = 0;
    bool                   isIn       = !block.empty();
    std::span<const Byte>  data;



    outUsed = 0;
    outLiterals.clear();

    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    type   = block[0] & kTypeMask;
    format = (block[0] >> kFormatShift) & kTypeMask;

    if (type == s_kLiteralsRaw || type == s_kLiteralsRle)
    {
        header = (format == 1) ? 2 : (format == 3) ? 3 : 1;
        isIn   = block.size() >= header;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        value      = GetLittle (block, 0, header);
        regenerate = (size_t) ((header == 1) ? value >> kShortShift : value >> kSizeShift);
        isIn       = regenerate <= s_kMaxLiterals && block.size() - header >= ((type == s_kLiteralsRaw) ? regenerate : 1);
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        if (type == s_kLiteralsRaw)
        {
            outLiterals.assign (block.begin() + (ptrdiff_t) header, block.begin() + (ptrdiff_t) (header + regenerate));
            outUsed = header + regenerate;
        }
        else
        {
            outLiterals.assign (regenerate, block[header]);
            outUsed = header + 1;
        }

        BAIL_OUT_IF (true, S_OK);
    }

    header = kHeaderBytes[(size_t) format];
    isIn   = block.size() >= header;
    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    value      = GetLittle (block, 0, header);
    regenerate = (size_t) ((value >> kSizeShift) & ((1ull << kSizeBits[(size_t) format]) - 1));
    compressed = (size_t) ((value >> (kSizeShift + kSizeBits[(size_t) format])) & ((1ull << kSizeBits[(size_t) format]) - 1));
    isIn       = regenerate <= s_kMaxLiterals && compressed <= block.size() - header;
    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    data    = block.subspan (header, compressed);
    outUsed = header + compressed;

    if (type == s_kLiteralsCompressed)
    {
        hr = ReadHuffmanTable (data, state.huffman, treeBytes);
        CHR (hr);

        state.hasHuffman = true;
        data             = data.subspan (treeBytes);
    }

    CBREx (state.hasHuffman, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outLiterals.resize (regenerate);

    if (format == 0)
    {
        hr = DecodeHuffmanStream (data, state.huffman, outLiterals);
        CHR (hr);
    }
    else
    {
        size_t                         segment = (regenerate + kStreams - 1) / kStreams;
        std::array<size_t, kStreams>   sizes   = {};
        size_t                         start   = kJumpBytes;
        size_t                         sum     = 0;

        isIn = data.size() >= kJumpBytes && regenerate >= segment * (kStreams - 1);
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        for (size_t i = 0; i < kStreams - 1; i++)
        {
            sizes[i] = (size_t) GetLittle (data, i * sizeof (uint16_t), sizeof (uint16_t));
            sum     += sizes[i];
        }

        isIn = sum <= data.size() - kJumpBytes;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        sizes[kStreams - 1] = data.size() - kJumpBytes - sum;

        for (size_t i = 0; i < kStreams; i++)
        {
            size_t  count = (i < kStreams - 1) ? segment : regenerate - segment * (kStreams - 1);

            hr = DecodeHuffmanStream (data.subspan (start, sizes[i]), state.huffman, std::span<Byte> (outLiterals).subspan (i * segment, count));
            CHR (hr);

            start += sizes[i];
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::ReadHuffmanTable
//
//  A header byte below 128 is the size of FSE-compressed weights, decoded
//  with two states in turn until the bits run out. From 128 up, it is 127
//  plus the count of weights that follow as 4-bit values, two to a byte.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::ReadHuffmanTable (std::span<const Byte> in, HuffmanTable & outTable, size_t & outUsed)
{
    constexpr Byte  kDirectFrom = 128;
    constexpr int   kDirectBase = 127;
    constexpr int   kNibbleBits = 4;
    constexpr Byte  kNibbleMask = 0x0F;



    HRESULT               hr      = S_OK;
    std::vector<Byte>     weights;
    bool                  isIn    = !in.empty();
    Byte                  header  = 0;



    outUsed = 0;

    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    header = in[0];

    if (header >= kDirectFrom)
    {
        size_t  count = (size_t) (header - kDirectBase);
        size_t  bytes = (count + 1) / 2;

        isIn = bytes <= in.size() - 1;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        for (size_t i = 0; i < count; i++)
        {
            Byte  pair = in[1 + i / 2];

            weights.push_back ((i % 2 == 0) ? (Byte) (pair >> kNibbleBits) : (Byte) (pair & kNibbleMask));
        }

        outUsed = 1 + bytes;
    }
    else
    {
        std::vector<int16_t>  counts;
        FseTable              table;
        BackwardBits          bits;
        int                   log    = 0;
        size_t                used   = 0;
        uint64_t              state1 = 0;
        uint64_t              state2 = 0;

        isIn = header <= in.size() - 1;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = ReadDistribution (in.subspan (1, header), s_kWeightsMaxLog, s_kMaxWeightSymbol, counts, log, used);
        CHR (hr);

        hr = BuildFseTable (counts, log, table);
        CHR (hr);

        hr = bits.Init (in.subspan (1 + used, header - used));
        CHR (hr);

        state1 = bits.Read (log);
        state2 = bits.Read (log);

        while (weights.size() < (size_t) s_kMaxWeightSymbol)
        {
            const FseEntry &  first = table.entries[(size_t) state1];

            weights.push_back ((Byte) first.symbol);
            state1 = first.baseline + bits.Read (first.bits);

            if (bits.remaining < 0)
            {
                weights.push_back ((Byte) table.entries[(size_t) state2].symbol);
                break;
            }

            const FseEntry &  second = table.entries[(size_t) state2];

            weights.push_back ((Byte) second.symbol);
            state2 = second.baseline + bits.Read (second.bits);

            if (bits.remaining < 0)
            {
                weights.push_back ((Byte) table.entries[(size_t) state1].symbol);
                break;
            }
        }

        outUsed = 1 + header;
    }

    hr = BuildHuffmanTable (weights, outTable);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::BuildHuffmanTable
//
//  The last symbol's weight is implied: the weights' powers of two sum to
//  just under a power of two, and the last weight makes up the rest. A
//  weight w is a code of maxBits + 1 - w bits. The table is indexed by the
//  next maxBits bits, the lowest weights first, each symbol in order.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::BuildHuffmanTable (const std::vector<Byte> & weights, HuffmanTable & outTable)
{
    HRESULT                hr      = S_OK;
    std::vector<Byte>      all     = weights;
    uint32_t               sum     = 0;
    uint32_t               rest    = 0;
    int                    maxBits = 0;
    std::vector<uint32_t>  starts (s_kHuffmanMaxBits + 2, 0);
    uint32_t               start   = 0;
    bool                   isValid = false;



    for (Byte weight : weights)
    {
        CBREx (weight <= s_kHuffmanMaxBits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        sum += (weight == 0) ? 0 : (1u << (weight - 1));
    }

    isValid = sum != 0 && weights.size() <= (size_t) s_kMaxWeightSymbol;
    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    maxBits = HighBit (sum) + 1;
    rest    = (1u << maxBits) - sum;

    CBREx (maxBits <= s_kHuffmanMaxBits && (rest & (rest - 1)) == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    all.push_back ((Byte) (HighBit (rest) + 1));

    for (int weight = 1; weight <= maxBits; weight++)
    {
        starts[(size_t) weight] = start;

        for (Byte w : all)
        {
            start += (w == weight) ? (1u << (weight - 1)) : 0;
        }
    }

    outTable.maxBits = maxBits;
    outTable.entries.assign ((size_t) 1 << maxBits, HuffmanEntry());

    for (size_t symbol = 0; symbol < all.size(); symbol++)
    {
        Byte      weight = all[symbol];
        uint32_t  length = (weight == 0) ? 0 : (1u << (weight - 1));

        for (uint32_t i = 0; i < length; i++)
        {
            outTable.entries[starts[weight] + i] = { (Byte) symbol, (Byte) (maxBits + 1 - weight) };
        }

        if (weight != 0)
        {
            starts[weight] += length;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::DecodeHuffmanStream
//
//  The stream has to end exactly at its start.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::DecodeHuffmanStream (std::span<const Byte> stream, const HuffmanTable & table, std::span<Byte> out)
{
    HRESULT       hr = S_OK;
    BackwardBits  bits;



    hr = bits.Init (stream);
    CHR (hr);

    for (Byte & value : out)
    {
        const HuffmanEntry &  entry = table.entries[(size_t) bits.Peek (table.maxBits)];

        value = entry.symbol;
        bits.Skip (entry.bits);
    }

    CBREx (bits.remaining == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::ReadDistribution
//
//  An FSE table description, read low bits first: 4 bits of accuracy log
//  less 5, then each symbol's count plus 1 in a variable number of bits,
//  until the counts add up to the table size. A count of 0 is followed by
//  2-bit counts of more zeros, repeated while they are 3.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::ReadDistribution (std::span<const Byte> in, int maxLog, int maxSymbol, std::vector<int16_t> & outCounts, int & outLog, size_t & outUsed)
{
    constexpr int  kLogBits    = 4;
    constexpr int  kLogBase    = 5;
    constexpr int  kRepeatBits = 2;
    constexpr int  kRepeatMore = 3;



    HRESULT   hr        = S_OK;
    uint64_t  position  = 0;
    uint64_t  total     = (uint64_t) in.size() * s_kByteBits;
    int32_t   remaining = 0;
    int32_t   threshold = 0;
    int       bitCount  = 0;
    bool      isDone    = false;

    auto  peek = [&] (int count) -> uint32_t
    {
        uint32_t  value = 0;

        for (int i = 0; i < count; i++)
        {
            uint64_t  at = position + (uint64_t) i;

            if (at < total)
            {
                value |= (uint32_t) ((in[(size_t) (at / s_kByteBits)] >> (at % s_kByteBits)) & 1) << i;
            }
        }

        return value;
    };



    outCounts.clear();

    outLog   = (int) peek (kLogBits) + kLogBase;
    position = kLogBits;

    CBREx (outLog <= maxLog, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    remaining = (1 << outLog) + 1;
    threshold = 1 << outLog;
    bitCount  = outLog + 1;

    while (remaining > 1 && (int) outCounts.size() <= maxSymbol)
    {
        int32_t  most  = (2 * threshold - 1) - remaining;
        int32_t  count = (int32_t) peek (bitCount - 1);

        if (count < most)
        {
            position += (uint64_t) (bitCount - 1);
        }
        else
        {
            count = (int32_t) peek (bitCount);

            if (count >= threshold)
            {
                count -= most;
            }

            position += (uint64_t) bitCount;
        }

        count--;
        remaining -= (count < 0) ? -count : count;
        outCounts.push_back ((int16_t) count);

        if (count == 0)
        {
            int  repeat = kRepeatMore;

            while (repeat == kRepeatMore)
            {
                repeat    = (int) peek (kRepeatBits);
                position += kRepeatBits;

                outCounts.insert (outCounts.end(), (size_t) repeat, 0);
            }
        }

        while (remaining < threshold && threshold > 1)
        {
            bitCount--;
            threshold >>= 1;
        }
    }

    isDone = remaining == 1 && (int) outCounts.size() <= maxSymbol + 1 && position <= total;
    CBREx (isDone, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outUsed = (size_t) ((position + s_kByteBits - 1) / s_kByteBits);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::BuildFseTable
//
//  Symbols of count -1 take one state each from the end. The others are
//  spread with a step of 5/8 of the table plus 3, passing over those last
//  states. Each state's bits and baseline come from how many states of its
//  symbol precede it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::BuildFseTable (const std::vector<int16_t> & counts, int accuracyLog, FseTable & outTable)
{
    HRESULT                hr       = S_OK;
    uint32_t               size     = 1u << accuracyLog;
    uint32_t               mask     = size - 1;
    uint32_t               step     = (size >> 1) + (size >> 3) + 3;
    uint32_t               high     = size - 1;
    uint32_t               position = 0;
    std::vector<uint32_t>  next (counts.size(), 0);



    outTable.accuracyLog = accuracyLog;
    outTable.entries.assign (size, FseEntry());

    for (size_t symbol = 0; symbol < counts.size(); symbol++)
    {
        if (counts[symbol] == -1)
        {
            outTable.entries[high--].symbol = (uint16_t) symbol;
            next[symbol]                    = 1;
        }
    }

    for (size_t symbol = 0; symbol < counts.size(); symbol++)
    {
        if (counts[symbol] <= 0)
        {
            continue;
        }

        next[symbol] = (uint32_t) counts[symbol];

        for (int16_t i = 0; i < counts[symbol]; i++)
        {
            outTable.entries[position].symbol = (uint16_t) symbol;

            do
            {
                position = (position + step) & mask;
            }
            while (position > high);
        }
    }

    CBREx (position == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (FseEntry & entry : outTable.entries)
    {
        uint32_t  state = next[entry.symbol]++;
        int       bits  = accuracyLog - HighBit (state);

        entry.bits     = (Byte) bits;
        entry.baseline = (uint16_t) ((state << bits) - size);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::BuildRleTable
//
////////////////////////////////////////////////////////////////////////////////

void ZstdDecoder::BuildRleTable (Byte symbol, FseTable & outTable)
{
    outTable.accuracyLog = 0;
    outTable.entries.assign (1, FseEntry { symbol, 0, 0 });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::ReadSequenceTable
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::ReadSequenceTable (
    std::span<const Byte>     in,
    int                       mode,
    int                       maxLog,
    int                       maxSymbol,
    std::span<const int16_t>  predefined,
    int                       predefinedLog,
    FseTable                & ioTable,
    size_t                  & outUsed)
{
    HRESULT               hr      = S_OK;
    int                   log     = 0;
    bool                  isValid = false;
    std::vector<int16_t>  counts;



    outUsed = 0;

    switch (mode)
    {
        case s_kModePredefined:
            counts.assign (predefined.begin(), predefined.end());

            hr = BuildFseTable (counts, predefinedLog, ioTable);
            CHR (hr);
            break;

        case s_kModeRle:
            isValid = !in.empty() && in[0] <= maxSymbol;
            CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            BuildRleTable (in[0], ioTable);
            outUsed = 1;
            break;

        case s_kModeFse:
            hr = ReadDistribution (in, maxLog, maxSymbol, counts, log, outUsed);
            CHR (hr);

            hr = BuildFseTable (counts, log, ioTable);
            CHR (hr);
            break;

        default:
            isValid = mode == s_kModeRepeat && !ioTable.entries.empty();
            CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
            break;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::ReadSequences
//
//  The count of sequences in 1 to 3 bytes, the modes of the literal length,
//  offset and match length tables, each table, then a backward bit stream:
//  the three initial states, then for each sequence the offset, match
//  length and literal length extra bits, then the states' updates.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::ReadSequences (std::span<const Byte> section, FrameState & state, std::vector<Sequence> & outSequences)
{
    constexpr Byte      kOneByteBelow  = 128;
    constexpr Byte      kTwoBytesBelow = 255;
    constexpr uint32_t  kLongBase      = 0x7F00;
    constexpr int       kModeMask      = 3;
    constexpr int       kLiteralShift  = 6;
    constexpr int       kOffsetShift   = 4;
    constexpr int       kMatchShift    = 2;



    HRESULT       hr           = S_OK;
    size_t        at           = 0;
    size_t        used         = 0;
    uint32_t      count        = 0;
    Byte          modes        = 0;
    bool          isIn         = false;
    BackwardBits  bits;
    uint64_t      literalState = 0;
    uint64_t      offsetState  = 0;
    uint64_t      matchState   = 0;



    outSequences.clear();

    BAIL_OUT_IF (section.empty(), S_OK);

    if (section[0] < kOneByteBelow)
    {
        count = section[0];
        at    = 1;
    }
    else if (section[0] < kTwoBytesBelow)
    {
        isIn = section.size() >= 2;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        count = ((uint32_t) (section[0] - kOneByteBelow) << s_kByteBits) + section[1];
        at    = 2;
    }
    else
    {
        isIn = section.size() >= 3;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        count = (uint32_t) GetLittle (section, 1, sizeof (uint16_t)) + kLongBase;
        at    = 3;
    }

    BAIL_OUT_IF (count == 0, S_OK);

    isIn = at < section.size();
    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    modes = section[at++];
    CBREx ((modes & kModeMask) == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = ReadSequenceTable (section.subspan (at), (modes >> kLiteralShift) & kModeMask, s_kLiteralLengthMaxLog, s_kLiteralLengthMaxSym,
                            s_kLiteralLengthDefault, s_kLiteralLengthLog, state.literalLengths, used);
    CHR (hr);
    at += used;

    hr = ReadSequenceTable (section.subspan (at), (modes >> kOffsetShift) & kModeMask, s_kOffsetMaxLog, s_kOffsetMaxSym,
                            s_kOffsetDefault, s_kOffsetLog, state.offsets, used);
    CHR (hr);
    at += used;

    hr = ReadSequenceTable (section.subspan (at), (modes >> kMatchShift) & kModeMask, s_kMatchLengthMaxLog, s_kMatchLengthMaxSym,
                            s_kMatchLengthDefault, s_kMatchLengthLog, state.matchLengths, used);
    CHR (hr);
    at += used;

    hr = bits.Init (section.subspan (at));
    CHR (hr);

    literalState = bits.Read (state.literalLengths.accuracyLog);
    offsetState  = bits.Read (state.offsets.accuracyLog);
    matchState   = bits.Read (state.matchLengths.accuracyLog);

    for (uint32_t i = 0; i < count; i++)
    {
        const FseEntry &  literal = state.literalLengths.entries[(size_t) literalState];
        const FseEntry &  offset  = state.offsets.entries[(size_t) offsetState];
        const FseEntry &  match   = state.matchLengths.entries[(size_t) matchState];
        Sequence          sequence;

        CBREx (offset.symbol <= s_kOffsetMaxSym && match.symbol <= s_kMatchLengthMaxSym && literal.symbol <= s_kLiteralLengthMaxSym,
               HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        sequence.offset   = (uint32_t) ((1ull << offset.symbol) + bits.Read (offset.symbol));
        sequence.match    = s_kMatchLengthBase[match.symbol] + (uint32_t) bits.Read (s_kMatchLengthBits[match.symbol]);
        sequence.literals = s_kLiteralLengthBase[literal.symbol] + (uint32_t) bits.Read (s_kLiteralLengthBits[literal.symbol]);

        outSequences.push_back (sequence);

        if (i + 1 < count)
        {
            literalState = literal.baseline + bits.Read (literal.bits);
            matchState   = match.baseline + bits.Read (match.bits);
            offsetState  = offset.baseline + bits.Read (offset.bits);
        }
    }

    CBREx (bits.remaining == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder::ExecuteSequences
//
//  Each sequence copies its literals, then its match from `offset` bytes
//  back. An offset value of 1 to 3 is a repeat offset; with no literals,
//  they select the second, the third, and the first less 1. Any offset other
//  than the first repeat moves to the front of the repeats.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZstdDecoder::ExecuteSequences (const std::vector<Sequence> & sequences, const std::vector<Byte> & literals, FrameState & state, std::span<Byte> out, size_t & ioWritten)
{
    constexpr uint32_t  kRepeatCodes = 3;



    HRESULT                    hr       = S_OK;
    size_t                     used     = 0;
    bool                       isIn     = false;
    std::array<uint32_t, 3>  & repeats  = state.repeats;



    for (const Sequence & sequence : sequences)
    {
        uint32_t  offset = 0;

        isIn = sequence.literals <= literals.size() - used && sequence.literals <= out.size() - ioWritten;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        std::copy_n (literals.begin() + (ptrdiff_t) used, sequence.literals, out.begin() + (ptrdiff_t) ioWritten);
        used      += sequence.literals;
        ioWritten += sequence.literals;

        if (sequence.offset > kRepeatCodes)
        {
            offset     = sequence.offset - kRepeatCodes;
            repeats[2] = repeats[1];
            repeats[1] = repeats[0];
            repeats[0] = offset;
        }
        else
        {
            uint32_t  index = sequence.offset - 1 + ((sequence.literals == 0) ? 1 : 0);

            if (index == 0)
            {
                offset = repeats[0];
            }
            else
            {
                offset = (index == kRepeatCodes) ? repeats[0] - 1 : repeats[index];

                if (index >= 2)
                {
                    repeats[2] = repeats[1];
                }

                repeats[1] = repeats[0];
                repeats[0] = offset;
            }
        }

        isIn = offset != 0 && offset <= ioWritten && sequence.match <= out.size() - ioWritten;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        for (uint32_t i = 0; i < sequence.match; i++)
        {
            out[ioWritten] = out[ioWritten - offset];
            ioWritten++;
        }
    }

    isIn = literals.size() - used <= out.size() - ioWritten;
    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    std::copy (literals.begin() + (ptrdiff_t) used, literals.end(), out.begin() + (ptrdiff_t) ioWritten);
    ioWritten += literals.size() - used;

Error:
    return hr;
}
