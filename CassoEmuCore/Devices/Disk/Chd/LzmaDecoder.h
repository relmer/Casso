#pragma once

#include "Pch.h"

class LzmaRangeDecoder;





////////////////////////////////////////////////////////////////////////////////
//
//  LzmaDecoder
//
//  An LZMA decoder written from the LZMA format specification: literals
//  coded by the bits of the byte before them, matches at a coded distance or
//  at one of the four most recent distances, and lengths of 2 to 273 bytes.
//  The stream has no header, as in a CHD file's `lzma` hunks: the properties
//  are given, and decoding stops when the output is full or at an end
//  marker. The output is the dictionary, so its size doesn't matter.
//
////////////////////////////////////////////////////////////////////////////////

class LzmaDecoder
{
public:
    //  lc, lp and pb of the properties byte.
    struct Properties
    {
        int  literalContextBits  = 3;
        int  literalPositionBits = 0;
        int  positionBits        = 2;
    };

    static HRESULT  Decode (std::span<const Byte> in, const Properties & properties, std::span<Byte> out);

private:
    static constexpr int  kStates          = 12;
    static constexpr int  kMaxPositionBits = 4;
    static constexpr int  kLengthStates    = 4;
    static constexpr int  kAlignBits       = 4;
    static constexpr int  kEndPosModel     = 14;
    static constexpr int  kFullDistances   = 1 << (kEndPosModel >> 1);
    static constexpr int  kLowBits         = 3;
    static constexpr int  kMidBits         = 3;
    static constexpr int  kHighBits        = 8;
    static constexpr int  kSlotBits        = 6;
    static constexpr int  kLiteralProbs    = 0x300;

    using Probs = std::vector<uint16_t>;

    struct LengthProbs
    {
        uint16_t  choice  = 0;
        uint16_t  choice2 = 0;
        Probs     low;
        Probs     mid;
        Probs     high;
    };

    struct Model
    {
        Probs        isMatch;
        Probs        isRep;
        Probs        isRepG0;
        Probs        isRepG1;
        Probs        isRepG2;
        Probs        isRep0Long;
        Probs        slots;
        Probs        special;
        Probs        align;
        Probs        literals;
        LengthProbs  length;
        LengthProbs  repLength;
    };

    LzmaDecoder (LzmaRangeDecoder & range, const Properties & properties, std::span<Byte> out);

    HRESULT   Run            ();
    void      DecodeLiteral  ();
    HRESULT   DecodeRep      (uint32_t posState, uint32_t & outLength, bool & outIsShort);
    uint32_t  DecodeDistance (uint32_t length);
    uint32_t  DecodeLength   (LengthProbs & length, uint32_t posState);

    static void  ResetLength (LengthProbs & length);

    static constexpr size_t  kReps = 4;

    LzmaRangeDecoder               & m_range;
    Properties                       m_properties;
    std::span<Byte>                  m_out;
    size_t                           m_at    = 0;
    uint32_t                         m_state = 0;
    std::array<uint32_t, kReps>      m_reps  = {};
    Model                            m_model;
};
