#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ZstdDecoder
//
//  Zstandard frames, as RFC 8878 specifies them, decoded into a buffer of
//  the data's size: raw, RLE and compressed blocks, Huffman-coded literals,
//  and sequences coded with FSE tables, with repeat offsets. A frame with a
//  dictionary ID is declined. Skippable frames are passed over, and
//  the content checksum isn't checked, since a CHD hunk has a CRC.
//
////////////////////////////////////////////////////////////////////////////////

class ZstdDecoder
{
public:
    //  The frames in `in`, filling `out` exactly.
    static HRESULT  Decode (std::span<const Byte> in, std::span<Byte> out);

private:
    struct FseEntry
    {
        uint16_t  symbol   = 0;
        Byte      bits     = 0;
        uint16_t  baseline = 0;
    };

    struct FseTable
    {
        int                    accuracyLog = 0;
        std::vector<FseEntry>  entries;
    };

    struct HuffmanEntry
    {
        Byte  symbol = 0;
        Byte  bits   = 0;
    };

    struct HuffmanTable
    {
        int                        maxBits = 0;
        std::vector<HuffmanEntry>  entries;
    };

    //  A backward bit stream: the last byte's highest set bit marks its end,
    //  and bits are read from there toward the start. Bits before the start
    //  read as zeros, and `remaining` goes below zero.
    struct BackwardBits
    {
        std::span<const Byte>  bytes;
        int64_t                remaining = 0;

        HRESULT   Init (std::span<const Byte> stream);
        uint64_t  Read (int count);
        uint64_t  Peek (int count) const;
        void      Skip (int count) { remaining -= count; }
    };

    struct Sequence
    {
        uint32_t  literals = 0;
        uint32_t  match    = 0;
        uint32_t  offset   = 0;
    };

    struct FrameState
    {
        HuffmanTable              huffman;
        bool                      hasHuffman = false;
        FseTable                  literalLengths;
        FseTable                  offsets;
        FseTable                  matchLengths;
        std::array<uint32_t, 3>   repeats    = { 1, 4, 8 };
    };

    static HRESULT   DecodeFrame          (std::span<const Byte> in, size_t & ioAt, std::span<Byte> out, size_t & ioWritten);
    static HRESULT   DecodeBlock          (std::span<const Byte> block, FrameState & state, std::span<Byte> out, size_t & ioWritten);
    static HRESULT   ReadLiterals         (std::span<const Byte> block, FrameState & state, size_t & outUsed, std::vector<Byte> & outLiterals);
    static HRESULT   ReadHuffmanTable     (std::span<const Byte> in, HuffmanTable & outTable, size_t & outUsed);
    static HRESULT   BuildHuffmanTable    (const std::vector<Byte> & weights, HuffmanTable & outTable);
    static HRESULT   DecodeHuffmanStream  (std::span<const Byte> stream, const HuffmanTable & table, std::span<Byte> out);
    static HRESULT   ReadDistribution     (std::span<const Byte> in, int maxLog, int maxSymbol, std::vector<int16_t> & outCounts, int & outLog, size_t & outUsed);
    static HRESULT   BuildFseTable        (const std::vector<int16_t> & counts, int accuracyLog, FseTable & outTable);
    static void      BuildRleTable        (Byte symbol, FseTable & outTable);
    static HRESULT   ReadSequenceTable    (std::span<const Byte> in, int mode, int maxLog, int maxSymbol, std::span<const int16_t> predefined, int predefinedLog, FseTable & ioTable, size_t & outUsed);
    static HRESULT   ReadSequences        (std::span<const Byte> section, FrameState & state, std::vector<Sequence> & outSequences);
    static HRESULT   ExecuteSequences     (const std::vector<Sequence> & sequences, const std::vector<Byte> & literals, FrameState & state, std::span<Byte> out, size_t & ioWritten);
    static int       HighBit              (uint32_t value);
};
