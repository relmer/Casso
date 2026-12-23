#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/Session/CaptureMarks.h"
#include "CassoLink/Session/CaptureStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureModuleModel
//
//  What the capture module sends for a read, worked out in C++ from the rules
//  in Capture.s, for a test to compare with what the module sends on an
//  emulated 6502. The values follow the encoder of version 15 step for step:
//  findrev's length, a copy checked for before a repeat, a repeat only within a
//  page, a move at the first values after a copy, and a token never past
//  RUNMAX bytes or CAPEND. For the build for a language card, the read is
//  shorter, the place in the stored turn follows the length, and a byte's
//  predecessor is the one CaptureStream::GetPredecessor returns, a copy or a
//  move in the stored turn ending at its page's end.
//
////////////////////////////////////////////////////////////////////////////////

class CaptureModuleModel
{
public:
    static constexpr size_t  kReadBytes  = 0x9000 - 0x5B00;
    static constexpr size_t  kCardBytes  = 0x9000 - 0x5C00;
    static constexpr size_t  kPage       = 256;
    static constexpr size_t  kFirstPage  = 0x5B;
    static constexpr size_t  kEndPage    = 0x90;
    static constexpr size_t  kMinLength  = 4800;
    static constexpr size_t  kMaxLength  = 7000;
    static constexpr size_t  kSample     = 1024;
    static constexpr size_t  kSampleLen  = 32;
    static constexpr size_t  kRunMax     = 129;
    static constexpr size_t  kMoveTries  = 32;
    static constexpr size_t  kMoveLength = 12;
    static constexpr Byte    kTopBit     = 0x80;
    static constexpr Byte    kLowBits    = 0x7F;
    static constexpr Byte    kPacketMark = 0xC1;
    static constexpr size_t  kPayload    = 1 + kPage + 2;
    static constexpr size_t  kRunRoom    = 0x5B00 - 0x5590;
    static constexpr size_t  kCardRoom   = 0x5C00 - 0x5710;

    //  search: the read's bytes it finds in the stored turn, from kFindAt on,
    //  up to the place kSearchEnd, and the bytes that confirm the place.
    static constexpr size_t  kFindAt     = 256;
    static constexpr size_t  kFindLength = 32;
    static constexpr size_t  kConfirmAt  = 1280;
    static constexpr size_t  kSearchEnd  = 0xEE00 - 0xD100;
    static constexpr size_t  kStored     = CassoLinkCodec::kStoredTurnPages * kPage;

    //  A build of the module: CAPBUF's page, RUNBUF's bytes, and whether it
    //  is the build for a language card.
    struct Build
    {
        size_t  firstPage = kFirstPage;
        size_t  runRoom   = kRunRoom;
        bool    isCard    = false;

        size_t  GetReadBytes() const { return (kEndPage - firstPage) * kPage; }
    };

    //  capbuild's places for the loop's copies of `copy` bytes from
    //  `capCode`, one for each page of the read, and after them the place of
    //  the RTS. A copy that would end in a page's last two bytes or past them
    //  starts at the next page.
    static std::vector<size_t>  GetLoopPlaces (size_t capCode, size_t copy, size_t pages)
    {
        static constexpr size_t  kAfter = 3;   // a JMP's bytes

        std::vector<size_t>  places;
        size_t               at     = capCode;



        for (size_t page = 0; page < pages; page++)
        {
            if (at % kPage + copy > kPage - kAfter)
            {
                at = (at / kPage + 1) * kPage;
            }

            places.push_back (at);
            at += copy;
        }

        places.push_back (at);
        return places;
    }

    static constexpr Build  kVersion15 { kFirstPage, kRunRoom, false };
    static constexpr Build  kCardBuild { 0x5C, kCardRoom, true };

    //  findrev: the first length at which the read's first kSampleLen bytes,
    //  and those from kSample, repeat with the marks ignored; 0 for none.
    static size_t  FindLength (const std::vector<Byte> & read)
    {
        for (size_t length = kMinLength; length <= kMaxLength; length++)
        {
            bool  repeats = true;

            for (size_t at = 0; repeats && at < kSampleLen; at++)
            {
                repeats = ((read[at] ^ read[at + length]) & kLowBits) == 0
                       && ((read[kSample + at] ^ read[kSample + at + length]) & kLowBits) == 0;
            }

            if (repeats)
            {
                return length;
            }
        }

        return 0;
    }

    //  search: the place in `stored` of the read's first byte, kNoPlace for
    //  none.
    static size_t  FindPlace (const std::vector<Byte> & read, const std::vector<Byte> & stored)
    {
        for (size_t found = kFindAt; found < kSearchEnd; found++)
        {
            bool  matches = true;

            for (size_t at = 0; matches && at < kFindLength; at++)
            {
                matches = (Byte) (read[kFindAt + at] | kTopBit) == stored[found + at]
                       && (Byte) (read[kConfirmAt + at] | kTopBit) == stored[found + kConfirmAt - kFindAt + at];
            }

            if (matches)
            {
                return found - kFindAt;
            }
        }

        return CaptureStream::kNoPlace;
    }

    //  The stored turn after a read is stored: its first kStored bytes, each with its
    //  top bit set.
    static std::vector<Byte>  MakeStoredTurn (const std::vector<Byte> & read)
    {
        std::vector<Byte>  stored (read.begin(), read.begin() + kStored);



        for (Byte & value : stored)
        {
            value |= kTopBit;
        }

        return stored;
    }

    //  setptrs: the most bytes a token at `at` can have.
    static size_t  GetTokenCap (size_t at, const Build & build = kVersion15)
    {
        size_t  page = build.firstPage + at / kPage;
        size_t  left = kPage - at % kPage;



        if (kEndPage - page >= 2 || left == kPage)
        {
            return kRunMax;
        }

        return std::min (left, kRunMax);
    }

    static bool  AreSameValue (Byte a, Byte b)
    {
        return ((a ^ b) & kLowBits) == 0;
    }

    //  A byte's predecessor, from the read or the stored turn.
    struct Source
    {
        const std::vector<Byte>                  & read;
        const std::vector<Byte>                  & stored;
        const CaptureStream::Predecessors        & from;

        bool  Find (size_t at, ptrdiff_t move, size_t & outAt, bool & outStored) const
        {
            return CaptureStream::GetPredecessor (at, from, move, outAt, outStored);
        }

        Byte  Get (size_t at, bool isStored) const
        {
            return isStored ? stored[at] : read[at];
        }
    };

    //  The encoding's length and values, as encode makes them before the
    //  marks; for the card's build, the place in `stored` after the length,
    //  searched for with `compare`.
    static std::vector<Byte>  EncodeValues (const std::vector<Byte> & read, const Build & build = kVersion15, const std::vector<Byte> & stored = {}, bool compare = false)
    {
        std::vector<Byte>            out;
        CaptureStream::Predecessors  from;
        size_t                       at        = 0;
        ptrdiff_t                    move      = 0;
        size_t                       movesLeft = 0;
        size_t                       source    = 0;
        bool                         isStored  = false;
        bool                         canCopy   = false;
        Source                       pred      { read, stored, from };



        from.length      = FindLength (read);
        from.place       = build.isCard && compare ? FindPlace (read, stored) : CaptureStream::kNoPlace;
        from.storedBytes = stored.size();

        out.push_back ((Byte) from.length);
        out.push_back ((Byte) (from.length >> 8));

        if (build.isCard)
        {
            out.push_back ((Byte) from.place);
            out.push_back ((Byte) (from.place >> 8));
        }

        canCopy = IsPageCopied (0, from, move);

        while (at < read.size())
        {
            size_t  cap     = GetTokenCap (at, build);
            size_t  copyCap = GetCopyCap (at, from, cap);
            size_t  count   = 0;
            Byte    value   = (Byte) (read[at] | kTopBit);
            size_t  y       = at % kPage;
            size_t  before  = at / kPage;

            if (canCopy && pred.Find (at, move, source, isStored) && AreSameValue (read[at], pred.Get (source, isStored)))
            {
                while (count < copyCap && AreSameValue (read[at + count], pred.Get (source + count, isStored)))
                {
                    count++;
                }

                if (count >= 3)
                {
                    out.push_back (0);
                    out.push_back ((Byte) (count - 2));
                    movesLeft = kMoveTries;
                    at       += count;
                    OnPage (at, before, from, move, canCopy);
                    continue;
                }
            }

            if (canCopy && movesLeft > 0)
            {
                movesLeft--;

                if (copyCap >= kMoveLength && TryMove (read, at, pred, move, out))
                {
                    continue;
                }
            }

            if (y + 2 < kPage && (read[at + 1] | kTopBit) == value && (read[at + 2] | kTopBit) == value)
            {
                count = 1;

                while (count < cap && (read[at + count] | kTopBit) == value)
                {
                    count++;
                }

                if (count >= 3)
                {
                    out.push_back (0);
                    out.push_back ((Byte) ((count - 3) | kTopBit));
                    out.push_back (value);
                    at += count;
                    OnPage (at, before, from, move, canCopy);
                    continue;
                }
            }

            out.push_back (value);
            at++;
            OnPage (at, before, from, move, canCopy);
        }

        return out;
    }

    //  newpage, when `at` is on another page than `before`: from the page
    //  copies are allowed from this read, the move cleared on it; before it,
    //  copies when the page's predecessors are all in the stored turn.
    static void  OnPage (size_t at, size_t before, const CaptureStream::Predecessors & from, ptrdiff_t & ioMove, bool & ioCanCopy)
    {
        size_t  page     = at / kPage;
        size_t  readPage = CaptureStream::GetReadPage (from.length);



        if (page == before)
        {
            return;
        }

        if (page == readPage)
        {
            ioMove = 0;
        }

        ioCanCopy = page >= readPage || IsPageCopied (page, from, ioMove);
    }

    //  cardok: a page before the read's copies with its predecessors in the
    //  stored turn.
    static bool  IsPageCopied (size_t page, const CaptureStream::Predecessors & from, ptrdiff_t move)
    {
        size_t  source   = 0;
        bool    isStored = false;
        bool    valid    = CaptureStream::GetPredecessor (page * kPage, from, move, source, isStored);



        return valid && isStored;
    }

    //  setcopy: a token's cap, and in the stored turn, no more than the
    //  page's bytes left.
    static size_t  GetCopyCap (size_t at, const CaptureStream::Predecessors & from, size_t cap)
    {
        bool  isStored = from.place != CaptureStream::kNoPlace && at / kPage < CaptureStream::GetReadPage (from.length);



        return isStored ? std::min (cap, kPage - at % kPage) : cap;
    }

    //  tokmove: the first of 1, -1, 2 and -2 by which the predecessor
    //  moved matches the next kMoveLength values, as a move token and added
    //  to `move`; false for none.
    static bool  TryMove (const std::vector<Byte> & read, size_t at, const Source & pred, ptrdiff_t & ioMove, std::vector<Byte> & ioOut)
    {
        for (ptrdiff_t delta : { 1, -1, 2, -2 })
        {
            size_t  source   = 0;
            bool    isStored = false;
            bool    matches  = pred.Find (at, ioMove + delta, source, isStored);

            for (size_t each = 0; matches && each < kMoveLength; each++)
            {
                matches = AreSameValue (read[at + each], pred.Get (source + each, isStored));
            }

            if (matches)
            {
                ioOut.insert (ioOut.end(), { 0, 0, (Byte) delta });
                ioMove += delta;
                return true;
            }
        }

        return false;
    }

    //  The move tokens in an encoding's values, each as the place in
    //  `encoded` of its 0, for a read of `count` bytes; `header` is the
    //  bytes ahead of the values.
    static std::vector<size_t>  FindMoves (const std::vector<Byte> & encoded, size_t count, size_t header = 2)
    {
        std::vector<size_t>  moves;
        size_t               at     = header;
        size_t               values = 0;



        while (values < count && at < encoded.size())
        {
            if (encoded[at] != 0)
            {
                values++;
                at++;
            }
            else if (encoded[at + 1] == 0)
            {
                moves.push_back (at);
                at += 3;
            }
            else if (encoded[at + 1] < kTopBit)
            {
                values += encoded[at + 1] + 2;
                at     += 2;
            }
            else
            {
                values += (encoded[at + 1] & kLowBits) + 3;
                at     += 3;
            }
        }

        return moves;
    }

    //  The marks as emarks sends them: a byte of CaptureMarks::kRuns and the
    //  runs when they fit in RUNBUF, else a byte of CaptureMarks::kBits and
    //  the bits. A read at 8 cycles, delay 0, is sent as bits.
    static void  AppendMarks (const std::vector<Byte> & read, Byte delay, std::vector<Byte> & ioOut, size_t runRoom = kRunRoom)
    {
        std::vector<Byte>  runs;



        CaptureMarks::EncodeRuns (read, runs);

        if (delay != 0 && runs.size() <= runRoom)
        {
            ioOut.push_back (CaptureMarks::kRuns);
            ioOut.insert (ioOut.end(), runs.begin(), runs.end());
        }
        else
        {
            ioOut.push_back (CaptureMarks::kBits);
            CaptureMarks::EncodeBits (read, ioOut);
        }
    }

    //  The bytes on the line for an encoding: a Capture data packet for each
    //  256 bytes, the last padded with zeros.
    static std::vector<Byte>  BuildPackets (std::vector<Byte> encoded)
    {
        std::vector<Byte>  line;
        Byte               check = kPacketMark ^ (Byte) kPayload ^ (Byte) (kPayload >> 8) ^ CassoLinkCodec::kCaptureData;



        encoded.resize ((encoded.size() + kPage - 1) / kPage * kPage, 0);

        for (size_t packet = 0; packet < encoded.size() / kPage; packet++)
        {
            std::span<const Byte>  data (encoded.data() + packet * kPage, kPage);
            Word                   crc  = CassoLinkCodec::ComputeCrc (data);
            Byte                   peor = (Byte) packet;

            line.insert (line.end(), { kPacketMark, (Byte) kPayload, (Byte) (kPayload >> 8), CassoLinkCodec::kCaptureData, check, (Byte) packet });
            line.insert (line.end(), data.begin(), data.end());
            line.push_back ((Byte) crc);
            line.push_back ((Byte) (crc >> 8));

            for (Byte b : data)
            {
                peor ^= b;
            }

            line.push_back ((Byte) (peor ^ (Byte) crc ^ (Byte) (crc >> 8)));
        }

        return line;
    }

    //  A read of a 16-sector track as the read loop stores it: a revolution
    //  of sync bytes, address fields and data fields, over and over from
    //  `first`. Each sync byte is stored marked, and each other byte with
    //  one chance in `strayShare` of a mark, as a read at 8 cycles marks a
    //  byte followed by one zero bit; 0 for none.
    static std::vector<Byte>  MakeRead (size_t first, uint32_t strayShare, uint32_t seed, size_t readBytes = kReadBytes)
    {
        static constexpr int     kSectors   = 16;
        static constexpr size_t  kSyncs     = 12;
        static constexpr size_t  kDataBytes = 343;

        std::vector<Byte>  revolution;
        std::vector<bool>  sync;
        std::vector<Byte>  read;



        auto  next = [&seed] ()
        {
            seed = seed * 1103515245u + 12345u;
            return (uint32_t) (seed >> 16);
        };

        auto  add = [&] (std::initializer_list<Byte> bytes, bool isSync)
        {
            for (Byte b : bytes)
            {
                revolution.push_back (b);
                sync.push_back (isSync);
            }
        };

        for (int number = 0; number < kSectors; number++)
        {
            for (size_t each = 0; each < kSyncs; each++)
            {
                add ({ 0xFF }, true);
            }

            add ({ 0xD5, 0xAA, 0x96, 0xFF, 0xFE, 0xAA, 0xAA, (Byte) (0xAA | (number >> 1)), (Byte) (0xAA | number), 0xFA, 0xFB, 0xDE, 0xAA, 0xEB }, false);

            for (size_t each = 0; each < kSyncs / 2; each++)
            {
                add ({ 0xFF }, true);
            }

            add ({ 0xD5, 0xAA, 0xAD }, false);

            for (size_t each = 0; each < kDataBytes; each++)
            {
                add ({ (Byte) (0x96 + next() % 0x69) }, false);
            }

            add ({ 0xDE, 0xAA, 0xEB }, false);
        }

        for (size_t at = 0; at < readBytes; at++)
        {
            size_t  in     = (first + at) % revolution.size();
            bool    marked = sync[in] || (strayShare != 0 && next() % strayShare == 0);

            read.push_back (marked ? (Byte) (revolution[in] & kLowBits) : revolution[in]);
        }

        return read;
    }
};
