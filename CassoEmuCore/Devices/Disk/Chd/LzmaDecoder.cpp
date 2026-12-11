#include "Pch.h"

#include "Devices/Disk/Chd/LzmaDecoder.h"
#include "Devices/Disk/Chd/LzmaRangeDecoder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder::LzmaDecoder
//
//  Every probability starts at even odds.
//
////////////////////////////////////////////////////////////////////////////////

LzmaDecoder::LzmaDecoder (LzmaRangeDecoder & range, const Properties & properties, std::span<Byte> out) :
    m_range      (range),
    m_properties (properties),
    m_out        (out)
{
    constexpr uint16_t  kInit         = LzmaRangeDecoder::kProbInit;
    constexpr size_t    kStateSlots   = (size_t) kStates << kMaxPositionBits;
    constexpr size_t    kSpecialProbs = 1 + kFullDistances - kEndPosModel;



    size_t  literalStates = (size_t) 1 << (properties.literalContextBits + properties.literalPositionBits);



    m_model.isMatch.assign    (kStateSlots, kInit);
    m_model.isRep.assign      (kStates, kInit);
    m_model.isRepG0.assign    (kStates, kInit);
    m_model.isRepG1.assign    (kStates, kInit);
    m_model.isRepG2.assign    (kStates, kInit);
    m_model.isRep0Long.assign (kStateSlots, kInit);
    m_model.slots.assign      ((size_t) kLengthStates << kSlotBits, kInit);
    m_model.special.assign    (kSpecialProbs, kInit);
    m_model.align.assign      ((size_t) 1 << kAlignBits, kInit);
    m_model.literals.assign   (literalStates * kLiteralProbs, kInit);

    ResetLength (m_model.length);
    ResetLength (m_model.repLength);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder::ResetLength
//
////////////////////////////////////////////////////////////////////////////////

void LzmaDecoder::ResetLength (LengthProbs & length)
{
    constexpr uint16_t  kInit       = LzmaRangeDecoder::kProbInit;
    constexpr size_t    kPosStates  = (size_t) 1 << kMaxPositionBits;



    length.choice  = kInit;
    length.choice2 = kInit;
    length.low.assign  (kPosStates << kLowBits, kInit);
    length.mid.assign  (kPosStates << kMidBits, kInit);
    length.high.assign ((size_t) 1 << kHighBits, kInit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder::Decode
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LzmaDecoder::Decode (std::span<const Byte> in, const Properties & properties, std::span<Byte> out)
{
    constexpr int  kMaxContextBits  = 8;
    constexpr int  kMaxLiteralBits  = 4;



    HRESULT           hr      = S_OK;
    LzmaRangeDecoder  range (in);
    bool              isValid = properties.literalContextBits >= 0 && properties.literalContextBits <= kMaxContextBits &&
                                properties.literalPositionBits >= 0 && properties.literalPositionBits <= kMaxLiteralBits &&
                                properties.positionBits >= 0 && properties.positionBits <= kMaxPositionBits;



    CBRAEx (isValid, E_INVALIDARG);

    hr = range.Init();
    CHR (hr);

    {
        LzmaDecoder  decoder (range, properties, out);

        hr = decoder.Run();
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder::Run
//
//  A literal, a short rep of one byte, or a match of a length; a distance
//  of all ones is the end marker. A match is cut at the end of the output.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LzmaDecoder::Run()
{
    constexpr uint32_t  kEndMarker       = 0xFFFFFFFFu;
    constexpr uint32_t  kLiteralStates   = 7;
    constexpr uint32_t  kMatchState      = 7;
    constexpr uint32_t  kMatchAfterMatch = 10;
    constexpr uint32_t  kMinMatch        = 2;



    HRESULT  hr      = S_OK;
    uint32_t posMask = (1u << m_properties.positionBits) - 1;
    bool     isRead  = false;
    bool     isFull  = false;



    while (m_at < m_out.size())
    {
        uint32_t  posState = (uint32_t) m_at & posMask;
        uint32_t  length   = 0;
        bool      isShort  = false;
        size_t    from     = 0;

        if (m_range.DecodeBit (m_model.isMatch[(m_state << kMaxPositionBits) + posState]) == 0)
        {
            DecodeLiteral();
            continue;
        }

        if (m_range.DecodeBit (m_model.isRep[m_state]) != 0)
        {
            hr = DecodeRep (posState, length, isShort);
            CHR (hr);

            if (isShort)
            {
                continue;
            }
        }
        else
        {
            m_reps[3] = m_reps[2];
            m_reps[2] = m_reps[1];
            m_reps[1] = m_reps[0];
            length    = DecodeLength (m_model.length, posState);
            m_state   = (m_state < kLiteralStates) ? kMatchState : kMatchAfterMatch;
            m_reps[0] = DecodeDistance (length);

            if (m_reps[0] == kEndMarker)
            {
                break;
            }

            CBREx ((size_t) m_reps[0] < m_at, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
        }

        length += kMinMatch;
        from    = m_at - m_reps[0] - 1;

        for (uint32_t i = 0; i < length && m_at < m_out.size(); i++)
        {
            m_out[m_at++] = m_out[from++];
        }
    }

    isRead = !m_range.HasOverrun();
    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isFull = m_at == m_out.size();
    CBREx (isFull, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder::DecodeLiteral
//
//  After a match, the literal's bits are decoded against the byte at the
//  last distance until one differs from it.
//
////////////////////////////////////////////////////////////////////////////////

void LzmaDecoder::DecodeLiteral()
{
    constexpr uint32_t  kByteValues     = 0x100;
    constexpr int       kByteBits       = 8;
    constexpr uint32_t  kFirstAfterLit  = 4;
    constexpr uint32_t  kFirstShortSub  = 10;
    constexpr uint32_t  kLongSub        = 6;
    constexpr uint32_t  kShortSub       = 3;
    constexpr uint32_t  kLiteralStates  = 7;



    uint32_t   prev     = (m_at > 0) ? m_out[m_at - 1] : 0;
    uint32_t   lpMask   = (1u << m_properties.literalPositionBits) - 1;
    uint32_t   litState = (((uint32_t) m_at & lpMask) << m_properties.literalContextBits) + (prev >> (kByteBits - m_properties.literalContextBits));
    uint16_t * probs    = &m_model.literals[(size_t) litState * kLiteralProbs];
    uint32_t   symbol   = 1;



    if (m_state >= kLiteralStates && m_at > m_reps[0])
    {
        uint32_t  matchByte = m_out[m_at - m_reps[0] - 1];

        while (symbol < kByteValues)
        {
            uint32_t  matchBit = (matchByte >> (kByteBits - 1)) & 1;
            uint32_t  bit      = 0;

            matchByte <<= 1;
            bit         = m_range.DecodeBit (probs[((1 + matchBit) << kByteBits) + symbol]);
            symbol      = (symbol << 1) | bit;

            if (matchBit != bit)
            {
                break;
            }
        }
    }

    while (symbol < kByteValues)
    {
        symbol = (symbol << 1) | m_range.DecodeBit (probs[symbol]);
    }

    m_out[m_at++] = (Byte) (symbol - kByteValues);

    m_state = (m_state < kFirstAfterLit) ? 0 : (m_state < kFirstShortSub) ? m_state - kShortSub : m_state - kLongSub;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder::DecodeRep
//
//  A match at one of the recent distances, moved to the front. A short rep
//  is one byte from the last distance, written here.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LzmaDecoder::DecodeRep (uint32_t posState, uint32_t & outLength, bool & outIsShort)
{
    constexpr uint32_t  kLiteralStates  = 7;
    constexpr uint32_t  kShortRep       = 9;
    constexpr uint32_t  kShortRepAfter  = 11;
    constexpr uint32_t  kRep            = 8;
    constexpr uint32_t  kRepAfter       = 11;



    HRESULT   hr       = S_OK;
    uint32_t  distance = 0;
    bool      hasBytes = m_at > 0;



    outLength  = 0;
    outIsShort = false;

    CBREx (hasBytes, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (m_range.DecodeBit (m_model.isRepG0[m_state]) == 0)
    {
        if (m_range.DecodeBit (m_model.isRep0Long[(m_state << kMaxPositionBits) + posState]) == 0)
        {
            CBREx ((size_t) m_reps[0] < m_at, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            m_state       = (m_state < kLiteralStates) ? kShortRep : kShortRepAfter;
            m_out[m_at]   = m_out[m_at - m_reps[0] - 1];
            m_at++;
            outIsShort    = true;

            BAIL_OUT_IF (true, S_OK);
        }
    }
    else
    {
        if (m_range.DecodeBit (m_model.isRepG1[m_state]) == 0)
        {
            distance = m_reps[1];
        }
        else
        {
            if (m_range.DecodeBit (m_model.isRepG2[m_state]) == 0)
            {
                distance = m_reps[2];
            }
            else
            {
                distance  = m_reps[3];
                m_reps[3] = m_reps[2];
            }

            m_reps[2] = m_reps[1];
        }

        m_reps[1] = m_reps[0];
        m_reps[0] = distance;
    }

    outLength = DecodeLength (m_model.repLength, posState);
    m_state   = (m_state < kLiteralStates) ? kRep : kRepAfter;

    CBREx ((size_t) m_reps[0] < m_at, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder::DecodeLength
//
//  0 to 7 from the low tree, 8 to 15 from the middle tree, 16 to 271 from
//  the high tree.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t LzmaDecoder::DecodeLength (LengthProbs & length, uint32_t posState)
{
    constexpr uint32_t  kMidBase  = 1u << kLowBits;
    constexpr uint32_t  kHighBase = kMidBase + (1u << kMidBits);



    if (m_range.DecodeBit (length.choice) == 0)
    {
        return m_range.DecodeTree (&length.low[(size_t) posState << kLowBits], kLowBits);
    }

    if (m_range.DecodeBit (length.choice2) == 0)
    {
        return kMidBase + m_range.DecodeTree (&length.mid[(size_t) posState << kMidBits], kMidBits);
    }

    return kHighBase + m_range.DecodeTree (length.high.data(), kHighBits);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder::DecodeDistance
//
//  A 6-bit slot by the length; slots from 4 up have direct bits after their
//  top two, coded by reverse trees below slot 14 and above it as even-odds
//  bits followed by four aligned bits.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t LzmaDecoder::DecodeDistance (uint32_t length)
{
    constexpr uint32_t  kFirstDirectSlot = 4;



    uint32_t  lengthState = std::min<uint32_t> (length, kLengthStates - 1);
    uint32_t  slot        = m_range.DecodeTree (&m_model.slots[(size_t) lengthState << kSlotBits], kSlotBits);
    int       directBits  = 0;
    uint32_t  distance    = 0;



    if (slot < kFirstDirectSlot)
    {
        return slot;
    }

    directBits = (int) (slot >> 1) - 1;
    distance   = (2 | (slot & 1)) << directBits;

    if (slot < (uint32_t) kEndPosModel)
    {
        return distance + m_range.DecodeReverseTree (&m_model.special[distance - slot], directBits);
    }

    distance += m_range.DecodeDirect (directBits - kAlignBits) << kAlignBits;

    return distance + m_range.DecodeReverseTree (m_model.align.data(), kAlignBits);
}
