#include "Pch.h"

#include "Devices/Disk/Chd/ChdBitReader.h"
#include "Devices/Disk/Chd/ChdHuffman.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChdHuffman::ChdHuffman
//
////////////////////////////////////////////////////////////////////////////////

ChdHuffman::ChdHuffman (int codes, int maxBits) :
    m_codes   (codes),
    m_maxBits (maxBits),
    m_lengths ((size_t) codes, 0),
    m_bits    ((size_t) codes, 0),
    m_lookup  ((size_t) 1 << maxBits, 0)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdHuffman::ImportTreeRle
//
//  Each length is a field of 3, 4 or 5 bits, by the longest length allowed.
//  A 1 is an escape: a second 1 is a length of 1, and any other value is a
//  length repeated the count in the next field plus 3 times.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdHuffman::ImportTreeRle (ChdBitReader & reader)
{
    constexpr int  kWideField   = 5;
    constexpr int  kMiddleField = 4;
    constexpr int  kNarrowField = 3;
    constexpr int  kWideFrom    = 16;
    constexpr int  kMiddleFrom  = 8;
    constexpr int  kEscape      = 1;
    constexpr int  kMinRepeat   = 3;



    HRESULT  hr      = S_OK;
    int      field   = (m_maxBits >= kWideFrom) ? kWideField : (m_maxBits >= kMiddleFrom) ? kMiddleField : kNarrowField;
    int      code    = 0;
    bool     isFull  = false;
    bool     isRead  = false;



    while (code < m_codes)
    {
        int  length = (int) reader.Read (field);
        int  repeat = 0;

        if (length != kEscape)
        {
            m_lengths[(size_t) code++] = (Byte) length;
            continue;
        }

        length = (int) reader.Read (field);

        if (length == kEscape)
        {
            m_lengths[(size_t) code++] = (Byte) length;
            continue;
        }

        repeat = (int) reader.Read (field) + kMinRepeat;

        CBREx (code + repeat <= m_codes, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        for (int i = 0; i < repeat; i++)
        {
            m_lengths[(size_t) code++] = (Byte) length;
        }
    }

    isFull = code == m_codes;
    CBREx (isFull, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = AssignCanonicalCodes();
    CHR (hr);

    BuildLookup();

    isRead = !reader.HasOverrun();
    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdHuffman::ImportTreeHuffman
//
//  A small code of 24 symbols first: the length of symbol 0, the first other
//  symbol with a length, then 3-bit lengths until a 7. Symbol 0 of the small
//  code is a run of the previous length, 3 bits plus 2 long, with more bits
//  after a 7; any other symbol is a length plus 1.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdHuffman::ImportTreeHuffman (ChdBitReader & reader)
{
    constexpr int  kSmallCodes   = 24;
    constexpr int  kSmallMaxBits = 6;
    constexpr int  kLengthBits   = 3;
    constexpr int  kStopLength   = 7;
    constexpr int  kRunBase      = 2;
    constexpr int  kRunLongFrom  = kStopLength + kRunBase;
    constexpr int  kFirstRle     = 9;



    HRESULT     hr          = S_OK;
    ChdHuffman  tree  (kSmallCodes, kSmallMaxBits);
    int         start       = 0;
    int         count       = 0;
    int         last        = 0;
    int         code        = 0;
    int         runBits     = 0;
    uint32_t    temp        = 0;
    bool        isFull      = false;
    bool        isRead      = false;



    tree.m_lengths[0] = (Byte) reader.Read (kLengthBits);
    start              = (int) reader.Read (kLengthBits) + 1;

    for (int index = 1; index < kSmallCodes; index++)
    {
        if (index < start || count == kStopLength)
        {
            tree.m_lengths[(size_t) index] = 0;
        }
        else
        {
            count = (int) reader.Read (kLengthBits);
            tree.m_lengths[(size_t) index] = (Byte) ((count == kStopLength) ? 0 : count);
        }
    }

    hr = tree.AssignCanonicalCodes();
    CHR (hr);

    tree.BuildLookup();

    for (temp = (uint32_t) (m_codes - kFirstRle); temp != 0; temp >>= 1)
    {
        runBits++;
    }

    while (code < m_codes)
    {
        int  value = (int) tree.DecodeOne (reader);
        int  run   = 0;

        if (value != 0)
        {
            last                       = value - 1;
            m_lengths[(size_t) code++] = (Byte) last;
            continue;
        }

        run = (int) reader.Read (kLengthBits) + kRunBase;

        if (run == kRunLongFrom)
        {
            run += (int) reader.Read (runBits);
        }

        for ( ; run != 0 && code < m_codes; run--)
        {
            m_lengths[(size_t) code++] = (Byte) last;
        }
    }

    isFull = code == m_codes;
    CBREx (isFull, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = AssignCanonicalCodes();
    CHR (hr);

    BuildLookup();

    isRead = !reader.HasOverrun();
    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdHuffman::AssignCanonicalCodes
//
//  The longest codes take the lowest values: each length's first code is
//  half the sum of the next longer length's first code and its count, and a
//  sum that doesn't halve evenly is a set of lengths that doesn't form a prefix code.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdHuffman::AssignCanonicalCodes()
{
    HRESULT                                     hr        = S_OK;
    std::vector<uint32_t>                       histogram (kMaxCodeLength + 1, 0);
    uint32_t                                    start     = 0;



    for (int code = 0; code < m_codes; code++)
    {
        int  length = m_lengths[(size_t) code];

        CBREx (length <= m_maxBits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        histogram[(size_t) length]++;
    }

    for (int length = kMaxCodeLength; length > 0; length--)
    {
        uint32_t  next = (start + histogram[(size_t) length]) >> 1;

        CBREx (length == 1 || next * 2 == start + histogram[(size_t) length], HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        histogram[(size_t) length] = start;
        start                      = next;
    }

    for (int code = 0; code < m_codes; code++)
    {
        int  length = m_lengths[(size_t) code];

        if (length > 0)
        {
            m_bits[(size_t) code] = histogram[(size_t) length]++;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdHuffman::BuildLookup
//
//  Every value of the longest length's bits that starts with a code maps to
//  its symbol and length.
//
////////////////////////////////////////////////////////////////////////////////

void ChdHuffman::BuildLookup()
{
    std::fill (m_lookup.begin(), m_lookup.end(), 0u);

    for (int code = 0; code < m_codes; code++)
    {
        int       length = m_lengths[(size_t) code];
        int       shift  = m_maxBits - length;
        uint32_t  value  = ((uint32_t) code << kLookupBitsShift) | (uint32_t) length;
        size_t    first  = 0;
        size_t    last   = 0;

        if (length == 0)
        {
            continue;
        }

        first = (size_t) m_bits[(size_t) code] << shift;
        last  = ((size_t) (m_bits[(size_t) code] + 1) << shift) - 1;

        if (last >= m_lookup.size())
        {
            continue;
        }

        std::fill (m_lookup.begin() + (ptrdiff_t) first, m_lookup.begin() + (ptrdiff_t) last + 1, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdHuffman::DecodeOne
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ChdHuffman::DecodeOne (ChdBitReader & reader) const
{
    uint32_t  entry = m_lookup[reader.Peek (m_maxBits)];



    reader.Skip ((int) (entry & kLookupBitsMask));

    return entry >> kLookupBitsShift;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdHuffman::DecodeBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdHuffman::DecodeBytes (std::span<const Byte> in, std::span<Byte> out)
{
    constexpr int  kByteCodes   = 256;
    constexpr int  kByteMaxBits = 16;



    HRESULT       hr      = S_OK;
    ChdBitReader  reader (in);
    ChdHuffman    huffman (kByteCodes, kByteMaxBits);
    bool          isRead  = false;



    hr = huffman.ImportTreeHuffman (reader);
    CHR (hr);

    for (Byte & value : out)
    {
        value = (Byte) huffman.DecodeOne (reader);
    }

    isRead = !reader.HasOverrun();
    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}
