#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureStream
//
//  A raw read of one quarter-track position, as the capture module stores
//  it: each disk byte in order, with its top bit clear when zero bits
//  followed it, as they follow a sync byte. The read is a little over two
//  revolutions, so the revolution is where the bytes start to repeat.
//
//  One revolution is written as bits for a WOZ track: each byte's eight
//  bits, and two zero bits after a byte both revolutions mark as followed by
//  zero bits. The mark is read once a byte, at a moment that varies by up
//  to a poll's length, so a byte is now and then marked when it isn't one;
//  both revolutions marking it rules that out.
//
////////////////////////////////////////////////////////////////////////////////

class CaptureStream
{
public:
    //  The shortest revolution: a 16-sector track all of sync bytes, at
    //  40 cycles each, is about 5,100 bytes.
    static constexpr size_t  kMinRevolutionBytes = 4000;
    static constexpr size_t  kMatchBytes         = 512;

    //  The bytes of a revolution: the first length from kMinRevolutionBytes
    //  at which kMatchBytes bytes repeat, with every byte after them that
    //  overlaps the next revolution the same but for one in a hundred. False
    //  for a read that doesn't repeat, as noise from an unformatted track
    //  doesn't.
    static bool  FindRevolution  (std::span<const Byte> bytes, size_t & outLength);

    //  The revolution of a read for which FindRevolution fails. A sector
    //  rewritten in place starts at a new bit offset, and a drive can read the
    //  bytes there differently on each turn, with one more or one fewer. So
    //  the turns are compared in chunks of s_kChunkBytes, each up to s_kMaxSlip
    //  bytes from its place, and three in four must repeat. The first chunk
    //  that repeats is where the revolution starts.
    static bool  FindUnevenRevolution (std::span<const Byte> bytes, size_t & outStart, size_t & outLength);

    //  Whether two reads' revolutions are the same track, wherever each one
    //  starts. Nine in ten of their chunks must match, since a drive can read
    //  the place where a write started differently each time.
    static bool  IsSameRevolution (std::span<const Byte> first, std::span<const Byte> second);

    //  One revolution of `length` bytes as bits, one to a byte, most
    //  significant first.
    static void  BuildRevolution (std::span<const Byte> bytes, size_t length, std::vector<uint8_t> & outBits);

    //  The bits of the byte at t of a revolution of length bytes.
    static void  AppendByte      (std::span<const Byte> bytes, size_t at, size_t length, std::vector<uint8_t> & ioBits);

    //  Whether a byte as stored was followed by zero bits.
    static bool  IsSync (Byte stored) { return (stored & s_kTopBit) == 0; }

    //  The capture module's encoding of `count` stored bytes (Capture.s): the
    //  revolution's length, low byte first; then each byte's value, with its
    //  top bit set, as itself, and 0 to begin a token: 1 to 127 for a copy of
    //  3 to 129 values a revolution earlier, $80 and up for a repeat of 3 to
    //  130 of the next value, and 0 then d to move the value a revolution
    //  earlier by d, a signed byte, from there on; then the marks, as module
    //  `moduleVersion` encodes them (CaptureMarks). Bytes past the last are
    //  padding. False when the tokens decode to more or fewer values, or copy
    //  or move to a place for which GetPredecessor returns false, or the marks
    //  are short.
    static bool  Decode (std::span<const Byte> encoded, size_t count, Byte moduleVersion, std::vector<Byte> & outBytes);

    //  The capture module for a language card's encoding: after the
    //  revolution's length, the read's place in the stored turn, low byte
    //  first, kNoPlace for none; then as Decode, with each byte's predecessor
    //  the one GetPredecessor returns. `stored` is the stored turn's values.
    static bool  DecodeTurn (std::span<const Byte> encoded, size_t count, Byte moduleVersion, std::span<const Byte> stored, std::vector<Byte> & outBytes, size_t & outPlace);

    //  Where a read's copies come from: its revolution's length, 0 for none,
    //  and with the capture module for a language card, the place in the
    //  stored turn of the read's first byte, kNoPlace for none, and the
    //  stored turn's length.
    static constexpr size_t  kNoPlace   = 0xFFFF;
    static constexpr size_t  kPageBytes = 256;

    struct Predecessors
    {
        size_t  length      = 0;
        size_t  place       = kNoPlace;
        size_t  storedBytes = 0;
    };

    //  The predecessor of byte `at`, for copies, with the predecessor moved
    //  by `move`. outStored is set when it is the stored turn's byte.
    static bool  GetPredecessor (size_t at, const Predecessors & from, ptrdiff_t move, size_t & outAt, bool & outStored);
    static bool  GetPredecessor (size_t at, size_t length, ptrdiff_t move, size_t & outAt);

    //  The page from which a read's predecessors are the bytes a revolution
    //  earlier: the one after the page with the revolution's first byte, past
    //  every page for a read with no revolution.
    static size_t  GetReadPage (size_t length);

private:
    static bool  IsSameChunk  (std::span<const Byte> values, size_t from, size_t to);
    static int   CountMatches (std::span<const Byte> first, size_t start, std::span<const Byte> second, size_t place);
    static int   CountRepeats (std::span<const Byte> values, size_t start, size_t length, int & outChunks, int & outExact);

    static bool  DecodeValues (std::span<const Byte> encoded, size_t & ioAt, size_t count, const Predecessors & from, std::span<const Byte> stored, std::vector<Byte> & outBytes);

    static constexpr Byte    s_kTopBit        = 0x80;
    static constexpr size_t  s_kMismatchShare = 100;
    static constexpr size_t  s_kChunkBytes    = 64;
    static constexpr size_t  s_kMaxSlip       = 8;
    static constexpr size_t  s_kMaxTurnBytes  = 7'500;  // the longest revolution, at 273 RPM; two of the shortest are longer
    static constexpr size_t  s_kMaxStart      = 1024;   // the last place FindUnevenRevolution starts from
    static constexpr int     s_kMinChunks     = 8;
    static constexpr int     s_kAnchors       = 8;      // the chunks IsSameRevolution looks for in the other read
    static constexpr int     s_kSamePercent   = 90;
    static constexpr Byte    s_kEscape        = 0x00;
    static constexpr Byte    s_kRepeatToken   = 0x80;   // and up: a repeat; below, a copy
    static constexpr Byte    s_kCountMask     = 0x7F;
    static constexpr size_t  s_kCopyBase      = 2;
    static constexpr size_t  s_kRepeatBase    = 3;
};
