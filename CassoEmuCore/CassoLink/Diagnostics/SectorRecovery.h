#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SectorClass
//
//  How sure the data of a sector is. NotRead is a sector the scan has not
//  come to, and ReadOnce one that a single read returned whole, with no
//  second read to confirm it yet. The other four are the classes a finished
//  scan has:
//
//    Good           two reads of the whole sector that pass and match
//    Recovered      two separate combinations of reads that pass and match
//    Reconstructed  data that only its checksum confirms
//    Unreadable     no data that passes, or data that passes in two
//                   versions with nothing to choose between them
//
//  The data field's checksum is six bits, so one bad read in 64 passes it by
//  chance. That is why a single read or combination that passes is neither
//  good nor recovered.
//
////////////////////////////////////////////////////////////////////////////////

enum class SectorClass : Byte
{
    NotRead       = 0,
    ReadOnce      = 1,
    Good          = 2,
    Recovered     = 3,
    Reconstructed = 4,
    Unreadable    = 5
};





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveredSector
//
//  A sector's class and data. `sector` is the address field's, the physical
//  sector. The data is zeros for a class with none.
//
////////////////////////////////////////////////////////////////////////////////

struct RecoveredSector
{
    int                                              track       = 0;
    int                                              sector      = 0;
    SectorClass                                      sectorClass = SectorClass::NotRead;
    std::array<Byte, NibbleFormat::kSectorByteSize>  data        = {};
};





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedField
//
//  One pass of a sector's data field in a capture: the disk bytes from the
//  end of the data prologue. isByPlace is set for a field whose address field
//  was damaged, and whose sector comes from its place after the last sector
//  with a good one.
//
////////////////////////////////////////////////////////////////////////////////

struct CapturedField
{
    int                sector    = 0;
    bool               isByPlace = false;
    std::vector<Byte>  nibbles;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecovery
//
//  The reads of one sector, and the data and class they add up to. AddRead
//  adds a read the Apple decoded, and AddField one pass of the data field
//  from a capture.
//
//  A weak spot changes a bit, and it can also add or drop one. The bytes
//  after an added or dropped bit all differ from the disk's, so captures
//  are compared bit by bit (CountVote): each pass is a stream of bits that
//  starts at the data prologue, each bit of the field is the one most
//  streams have, and a stream that disagrees is moved up to kMaxRealign bits
//  to where its next bits match.
//
//  Classify's combinations are votes of separate sets of captures. The two
//  passes of one capture are always in the same set.
//
////////////////////////////////////////////////////////////////////////////////

class SectorRecovery
{
public:
    using SectorData = std::array<Byte, NibbleFormat::kSectorByteSize>;

    static constexpr int     kMaxRealign   = 3;

    //  The bytes of a field a pass has: the data field's 343, and more for a
    //  stream with added bits.
    static constexpr size_t  kSpareNibbles = 8;
    static constexpr size_t  kPassNibbles  = NibbleFormat::kDataNibbleCount + kSpareNibbles;

    void         AddRead    (const SectorData & data);
    void         AddField   (int capture, std::span<const Byte> nibbles);
    SectorClass  Classify   (SectorData & outData) const;

    static bool  HasData    (SectorClass sectorClass);

    //  The data fields of track `track` in a capture's bytes, as the capture
    //  module stores them. A field after an address field of another track,
    //  or that can't be placed, isn't returned.
    static void  FindFields (std::span<const Byte> capture, int track, std::vector<CapturedField> & outFields);

    //  False for a field that is short, has a byte the 6-and-2 table
    //  doesn't, or fails its checksum.
    static bool  TryDecode  (std::span<const Byte> nibbles, SectorData & outData);

private:
    static constexpr int     kAppleRead       = -1;
    static constexpr int     kByteBits        = 8;
    static constexpr size_t  kFieldBits       = NibbleFormat::kDataNibbleCount * kByteBits;

    //  The bits compared to choose a stream's move, and how much more a move
    //  must score than no move does.
    static constexpr size_t  kWindowBits      = 16;
    static constexpr int     kMinGain         = 2;

    //  A stream that disagreed with more than kLostLimit of the last 32
    //  bits isn't counted until it matches again.
    static constexpr int     kLostLimit       = 10;

    static constexpr Byte    kNoBit           = 2;
    static constexpr Byte    kTopBit          = 0x80;

    //  Distances in a track, in bytes: from an address prologue to the data
    //  prologue after it, the most it can be, and from one sector to the
    //  next when a capture has too few to measure it.
    static constexpr size_t  kAddressToData   = 20;
    static constexpr size_t  kMaxToData       = 48;
    static constexpr size_t  kNominalSpan     = 390;

    //  Fewer distances between data fields than this don't replace
    //  kNominalSpan.
    static constexpr size_t  kMinMeasured     = 3;

    static constexpr size_t  kPrologueNibbles = 3;
    static constexpr size_t  kAddressNibbles  = 8;

    struct Read
    {
        int         capture = kAppleRead;
        SectorData  data    = {};
    };

    struct Pass
    {
        int                capture = 0;
        std::vector<Byte>  nibbles;
    };

    //  A pass in a vote. The stream's bit for bit `at` of the field is bit
    //  at + offset. Its bits before `resumeAt` were dropped, so it isn't
    //  counted there. `recent` has a bit set for each of the last 32 bits it
    //  disagreed with.
    struct Stream
    {
        std::vector<Byte>  bits;
        ptrdiff_t          offset   = 0;
        size_t             resumeAt = 0;
        uint32_t           recent   = 0;
    };

    //  What a vote of some of the captures decoded to.
    struct Vote
    {
        bool        isGood = false;
        SectorData  data   = {};
    };

    struct AddressField
    {
        size_t  at     = 0;
        int     sector = 0;
        bool    isOurs = false;
        bool    isGood = false;
    };

    using CaptureFilter = std::function<bool (int capture)>;

    bool  TryGetRepeatedRead  (SectorData & outData) const;
    bool  TryGetSeparateMatch (const Vote & even, const Vote & odd, SectorData & outData) const;
    bool  TryGetOnlyVersion   (const Vote & all, const Vote & even, const Vote & odd, SectorData & outData) const;
    Vote  CountVote           (const CaptureFilter & isIncluded) const;
    int   GetCaptureRank      (int capture) const;

    static bool  IsLost         (const Stream & stream) { return std::popcount (stream.recent) > kLostLimit; }
    static Byte  GetBit         (const Stream & stream, size_t at, ptrdiff_t move = 0);
    static Byte  GetMajority    (const std::vector<Stream> & streams, size_t at);
    static void  RealignStreams (std::vector<Stream> & ioStreams, size_t at, Byte voted);
    static void  Realign        (std::span<const Byte> reference, size_t at, Stream & ioStream);

    static bool          IsPrologueAt  (std::span<const Byte> bytes, size_t at, Byte third);
    static AddressField  ReadAddress   (std::span<const Byte> bytes, size_t at, int track);
    static size_t        MeasureSpan   (std::span<const Byte> bytes);
    static int           MeasureStride (std::span<const Byte> bytes, int track, size_t span);
    static bool          TryPlace      (const AddressField & last, size_t dataAt, size_t span, int stride, int & outSector);

    std::vector<Read>  m_reads;
    std::vector<Pass>  m_passes;
};
