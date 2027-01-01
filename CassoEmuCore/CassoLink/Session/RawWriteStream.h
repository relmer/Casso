#pragma once

#include "Pch.h"

class DiskImage;
struct RawWriteTrack;
struct RawWriteArcPlan;



//  The changes FitToTurn makes to a stream, for the log.
struct RawWriteFit
{
    size_t  cells       = 0;        // the stream's cells before
    size_t  written     = 0;        // and after
    size_t  turn        = 0;        // the turn's cells
    size_t  longest     = 0;        // the most cells the write could have and fit
    size_t  addedSyncs  = 0;        // sync bytes added ahead of the seam
    size_t  tailSyncs   = 0;        // sync bytes dropped from the run at the end
    size_t  weakCells   = 0;        // zero bits dropped from weak-bit runs
    size_t  gapSyncs    = 0;        // sync bytes dropped from runs between sectors
    size_t  cutBytes    = 0;        // bytes cut from the end of a track too long to fit
    size_t  cutCells    = 0;        // and their cells
    size_t  seamCell    = 0;        // the source track's cell the first source byte written starts at
    size_t  sourceCells = 0;        // the source track's cells
    size_t  leadCells   = 0;        // the cells of the sync bytes added ahead of that byte
    bool    fits        = false;
};



//  A position not written in a raw write, and the reason, for the log.
struct RawWriteSkip
{
    enum class Reason
    {
        OffCenterRead,      // the tracks beside it read off center (DropOffCenterReads)
        NoBits,             // a flux track with no data, as an empty or damaged one is
    };

    int     position = 0;
    Reason  reason   = Reason::OffCenterRead;
};





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStream
//
//  A track as the raw write module writes it (RawWrite.s): a list of bytes,
//  each a value stored in the drive's data register and the count of zero
//  bits written after it. The controller shifts the register out a cell
//  every 4 cycles and shifts in zeros, so a byte stored k cells after the
//  one before is followed by k - 8 zero bits: a 10-bit sync byte is $FF
//  with 2 zeros, and a long zero run, as a weak-bit area has, is $00 bytes
//  with many.
//
//  A WOZ track's bits are split into bytes of eight bits each, and the zero
//  bits after each are its zeros, up to kMaxZeros. The split starts at the
//  track's seam (FindSeam), so the end of its bits, padded to a whole byte,
//  falls in sync bytes or junk rather than in a sector. A NIB or NB2 track's
//  nibbles are written as they are, and $FF in a run of kSyncRun or more
//  is written as a 10-bit sync byte.
//
////////////////////////////////////////////////////////////////////////////////

class RawWriteStream
{
public:
    static constexpr size_t  kMaxZeros     = 120;
    static constexpr size_t  kSyncZeros    = 2;
    static constexpr size_t  kSyncRun      = 5;
    static constexpr size_t  kBitsPerByte  = 8;

    //  The most bytes a track can have: the module's buffers are 26 pages.
    static constexpr size_t  kMaxBytes     = 26 * 256;
    static constexpr size_t  kModuleZeros  = 7;

    //  The quarter-track positions the module writes, 0 to 139.
    static constexpr int     kWritablePositions = 140;

    std::vector<Byte>  values;
    std::vector<Byte>  zeros;
    size_t             seamCell    = 0;    // the source track's cell the first byte starts at
    size_t             sourceCells = 0;    // the source track's cells, 0 when not known

    //  `bits`, one to a byte, most significant first, as one revolution.
    static void    FromBits    (std::span<const uint8_t> bits, RawWriteStream & outStream);

    //  A NIB or NB2 track. A track that repeats, as a NIB track read for
    //  longer than a revolution does, is cut to one revolution first.
    static void    FromNibbles (std::span<const Byte> nibbles, RawWriteStream & outStream);

    //  A disk image slot: a bit track's bits, or a flux track's bits as the
    //  data separator decodes them (FluxBitView). The module writes at the
    //  controller's fixed cell, so flux timing finer than a cell can't be
    //  written.
    //  False when the slot has no bits. outVariedBitRate is set for a flux
    //  track whose bit rate varies along it (FluxBitView::HasVariedBitRate),
    //  which the write can't copy.
    static bool    TryFromSlot (const DiskImage & image, int slot, RawWriteStream & outStream, bool & outVariedBitRate);

    //  The length of the first revolution of a nibble track: the first
    //  length from s_kMinRevolution at which s_kMatchBytes nibbles repeat.
    //  The track's whole length when none repeats.
    static size_t  FindRevolution (std::span<const Byte> nibbles);

    //  The bit cells the stream writes.
    size_t  GetCellCount() const;

    //  Whether a file is a WOZ, NIB or NB2 image, whose tracks are written
    //  as they are rather than as sectors.
    static bool     IsRawImage    (std::span<const Byte> fileBytes);

    //  A raw image's tracks to write, in order of position: each whole track
    //  with data, and each half or quarter position whose data differs from
    //  the whole tracks on either side and isn't them read off center
    //  (DropOffCenterReads), with outSkipped the positions left out: those
    //  and any whose track has no bits (TryFromSlot). A stream at several
    //  positions in a row is written once: at a whole track when it has one,
    //  and otherwise at the half track, the middle of three positions.
    //  Positions less than a full track apart with arcs of data (RawWriteArcs)
    //  are one entry with a plan, after the erases of their positions.
    //  ERROR_INVALID_DATA for a file that doesn't load, with outTooLong the
    //  first position of a track longer than the module's buffers, or -1.
    //  A fat track's erases and ring come first (FatTrackWrite::PlanImage).
    static HRESULT  GetImageTracks (std::span<const Byte> fileBytes, std::vector<RawWriteTrack> & outTracks, std::vector<RawWriteSkip> & outSkipped, int & outTooLong);

    //  GetImageTracks's tracks with every fat track as separate whole tracks.
    //  outImage has a WOZ file's tracks, and is empty for a NIB or NB2 file.
    static HRESULT  ListImageTracks (std::span<const Byte> fileBytes, DiskImage & outImage, std::vector<RawWriteTrack> & outTracks, std::vector<RawWriteSkip> & outSkipped, int & outTooLong);

    //  Whether a quarter-track position's stream is only the whole tracks on
    //  either side read off center, as a capture stores it: each D5 AA in it
    //  begins s_kSectorBytes bytes found in one of them, and no sector's data
    //  nor most of the stream is missing from both. A half track with a
    //  sector or a stream that neither has, as copy protection reads, isn't.
    //  Writing an off-center read would overwrite the track beside it. Either
    //  neighbor can be null.
    static bool     IsOffCenterRead (const RawWriteStream & quarter, const RawWriteStream * below, const RawWriteStream * above);

    //  Whether a track has data that isn't in the tracks beside it: a sector,
    //  or most of the track (IsOtherTrack).
    static bool     HasOtherData    (const RawWriteStream & track, const RawWriteStream * below, const RawWriteStream * above);

    //  Whether most of a track isn't in the tracks beside it.
    static bool     IsOtherTrack    (const RawWriteStream & track, const RawWriteStream * below, const RawWriteStream * above);

    //  Drops each quarter position that is IsOffCenterRead, and sets
    //  isMostlyCopy for one that is written but isn't IsOtherTrack. A whole track
    //  beside a half track that is written becomes an erase of sync bytes,
    //  moved ahead of the half track, when it is only that half track's edge
    //  (IsHalfTrackEdge) and has no other sector. outSkipped has the positions
    //  dropped, other than those erased. `planned` has the tracks written as
    //  a plan's arcs, which the quarter positions beside them are compared with.
    static void     DropOffCenterReads (std::vector<RawWriteTrack> & ioTracks, std::vector<RawWriteSkip> & outSkipped, std::span<const RawWriteTrack> planned = {});

    //  Drops each odd quarter position with the same stream as the half track
    //  beside it.
    static void     DropHalfTrackCopies (std::vector<RawWriteTrack> & ioTracks);

    //  A track for the activity log: its bits, the most that fit the drive's
    //  turn, and the sync bytes and weak bits added or dropped to fit. The
    //  positions not written get a sentence for each reason, or none when
    //  there are none.
    static std::string  DescribeTrack   (const RawWriteTrack & track, const RawWriteFit & fit);
    static std::string  DescribeSkipped (const std::vector<RawWriteSkip> & skipped);

    //  One line for the tracks whose bit rate varies, or none.
    static std::string  DescribeVariedBitRate (const std::vector<RawWriteTrack> & tracks);

    //  The stream rotated to start at its seam (FindSeam), the middle of a
    //  sync run, with at least s_kSeamSyncs sync bytes ahead of the seam, so
    //  that the write, with the cells the module writes around it, is longer
    //  than `cells`, one turn of the drive: its end then overlaps its start,
    //  on those sync bytes only. For a stream too long for that, sync bytes
    //  are dropped from the run at its end, then filler from the gaps
    //  between sectors (DropGapFiller), then bits from its longest runs of
    //  zero bits, which are weak-bit stretches, to no fewer than
    //  s_kWeakZeros, and last bytes from its end, past the seam's sync bytes.
    //  False when the excess can't be dropped without cutting bytes. outFit
    //  has what was added, dropped and cut.
    bool    FitToTurn (size_t cells, RawWriteFit & outFit);

    //  One line for the tracks too long for a turn of `cells` after
    //  FitToTurn, with the bits each is over by, or none when every track
    //  fits. Tracks written as arcs are left out.
    static std::string  DescribeOverruns (const std::vector<RawWriteTrack> & tracks, size_t cells);

    //  The end-of-write message for tracks that wrapped around and tracks
    //  truncated to fit, by quarter-track position, or none for neither.
    static std::string  DescribeUnfitTracks (const std::vector<int> & wrapped, const std::vector<int> & cut);

    //  The bits the stream writes, one to a byte, for a check of FromBits.
    void    ToBits (std::vector<uint8_t> & outBits) const;

    //  The bits the module writes, as BuildModuleStream has them: a weak-bit
    //  run has its s_kWeakFlux bytes. Empty when the stream doesn't fit.
    void    ToWrittenBits (std::vector<uint8_t> & outBits) const;

    //  The stream as the raw write module takes it: kMaxBytes values, then
    //  kMaxBytes counts of zeros, each 0 to kModuleZeros. A byte with more
    //  zeros is written as the byte with the remainder of eight, then a $00
    //  byte with no zeros for each eight, or for a weak-bit run of
    //  s_kWeakZeros or more, an s_kWeakFlux byte. False when that is more
    //  than kMaxBytes bytes.
    bool    BuildModuleStream (std::vector<Byte> & outStream, size_t & outCount) const;

    //  The stream's bytes as BuildModuleStream has them, added to a list of
    //  values and a list of counts of zeros.
    void    AppendModuleBytes (std::vector<Byte> & ioValues, std::vector<Byte> & ioZeros) const;

    //  An erase of sync bytes for a track of `cells`: runs of sync bytes,
    //  each ended by a byte that isn't one, a little shorter than the track.
    static void  MakeErase       (size_t cells, RawWriteStream & outStream);

    //  An erase with no flux changes, for a turn of `cells`: $00 bytes, each
    //  with kModuleZeros zeros, s_kEraseExtra longer than the turn,
    //  so the old track is fully erased on a slow drive.
    static void  MakeNoFluxErase (size_t cells, RawWriteStream & outStream);

private:
    static constexpr size_t  s_kMinRevolution = 5600;
    static constexpr size_t  s_kMatchBytes    = 64;
    static constexpr Byte    s_kSyncValue     = 0xFF;
    static constexpr size_t  s_kOverlapCells  = 40;
    static constexpr Byte    s_kPrologFirst   = 0xD5;
    static constexpr Byte    s_kPrologSecond  = 0xAA;
    static constexpr size_t  s_kDataBytes     = 343;      // a 16-sector data field's bytes, with its checksum
    static constexpr size_t  s_kThirteenBytes = 411;      // a 13-sector data field's bytes, with its checksum
    static constexpr Byte    s_kThirteenThird = 0xB5;     // the third byte of a 13-sector address field's D5 AA B5 prolog, and of Ultima IV's data fields'
    static constexpr size_t  s_kAddressReach  = 64;       // the bytes before a data prolog its address field's prolog is looked for in
    static constexpr Byte    s_kEpilogFirst   = 0xDE;     // the first byte of a field's DE AA EB epilog
    static constexpr size_t  s_kEpilogBytes   = 3;        // an epilog's bytes
    static constexpr size_t  s_kGroupBytes    = 200;      // the stretch a group of prologs is counted over
    static constexpr size_t  s_kMarginShare   = 500;      // a fitted track's margin under the longest fit, as a share of the turn
    static constexpr Byte    s_kDataThird     = 0xAD;     // the third byte of a data field's D5 AA AD prolog
    static constexpr size_t  s_kPrologBytes   = 3;        // a prolog's bytes
    static constexpr size_t  s_kWeakZeros     = 16;       // the fewest zero bits FitToTurn leaves in a weak-bit run it shortens, and the shortest run written as weak
    static constexpr Byte    s_kWeakFlux      = 0x80;     // a weak-bit run's filler byte: one flux change, then seven cells with none
    static constexpr size_t  s_kSectorBytes   = 16;       // the bytes from a D5 AA that IsOffCenterRead looks for in the tracks beside
    static constexpr double  s_kOtherShare    = 0.5;      // the share of a sector or a stream found in no track beside it that makes it different data (HasOtherData)
    static constexpr double  s_kMisreadStarts = 0.25;     // the most of an off-center read's sector starts that are in no track beside it
    static constexpr size_t  s_kMisreadBytes  = 4;        // the most bytes of such a start, of s_kSectorBytes, that differ from one beside it. Other data differs by 7 or more on the disks measured
    static constexpr double  s_kUnreadable    = 0.05;     // the most of a stream that is unreadable when it is a track rather than an off-center read
    static constexpr size_t  s_kMinSector     = 128;      // the bytes from a D5 AA to the next, below which it is an address field or a piece of a sector
    static constexpr size_t  s_kChunkBytes    = 12;       // the chunk GetSharedPart looks for in the tracks beside
    static constexpr double  s_kBleedShare    = 0.75;     // the part of a whole track found in the half track beside that makes it that half track's edge
    static constexpr size_t  s_kDataValues    = 5;        // the different bytes of a chunk that is data, rather than sync bytes or filler
    static constexpr size_t  s_kMinDataChunks = 16;       // the fewest chunks of data of a track that has data. Noise on a blank one has up to 12 on the disks measured
    static constexpr double  s_kDataShare     = 0.25;     // the least of that data found in the half track beside when the track is its edge
    static constexpr Byte    s_kEraseEnd      = 0x96;     // the byte that ends each of an erase's sync runs
    static constexpr size_t  s_kEraseRun      = 16;       // an erase's sync run and the byte that ends it
    static constexpr size_t  s_kErasePercent  = 97;       // an erase's length, as a percentage of the track it replaces
    static constexpr size_t  s_kEraseExtra    = 1;        // the part of a turn added to an erase with no flux changes, as a percentage

    //  The cells the module writes around the stream: ahead of it, the
    //  self-sync byte write mode starts with (rplay in RawWrite.s);
    //  after it, the program's self-sync byte and the zero bits the drive
    //  writes until write mode is turned off (pdone in Program.s).
    static constexpr size_t  s_kLeadInCells   = kBitsPerByte + kSyncZeros;
    static constexpr size_t  s_kLeadOutCells  = 15;

    //  The fewest sync bytes ahead of the seam: enough to take the most the
    //  end of the write can overlap the stream, and s_kResyncSyncs more for a
    //  drive to frame bytes again after the zero bits it ends with.
    static constexpr size_t  s_kResyncSyncs   = 4;
    static constexpr size_t  s_kSeamSyncs     = (2 * s_kOverlapCells - s_kLeadInCells + kBitsPerByte + kSyncZeros - 1) / (kBitsPerByte + kSyncZeros) + s_kResyncSyncs;

    //  The fewest sync bytes at the end of the stream after FitToTurn, ahead
    //  of the self-sync bytes the module writes after it.
    static constexpr size_t  s_kTailSyncs     = 4;

    //  The fewest sync bytes in a run between sectors after FitToTurn: five
    //  for a drive to frame bytes from any bit it starts reading at, and one
    //  for the drive's speed. No sync byte is dropped from a run with fewer.
    static constexpr size_t  s_kGapSyncs      = 6;

    //  The most cells a stream can have, for a turn of `cells`, when its sync
    //  bytes ahead of the seam are `headCells`.
    static size_t  GetLongestFit (size_t cells, size_t headCells);

    //  Drops one byte of filler between sectors, in the bytes from `first` up
    //  to `end`, and its cells from ioTotal. A gap is a run of one byte with
    //  a sync byte in it. Its filler is its bytes with no zero bits after,
    //  such as the 8-bit $FF ahead of nordbert's sync bytes, and its sync
    //  bytes past s_kGapSyncs. The byte comes from the gap with the most
    //  filler, so that every gap is trimmed evenly. False when no gap has filler.
    bool  DropGapFiller (size_t first, size_t end, size_t & ioTotal);

    //  `bits` split into bytes of eight bits each and the zero bits after,
    //  with outStarts each byte's first bit.
    static void    Split         (std::span<const uint8_t> bits, RawWriteStream & outStream, std::vector<size_t> & outStarts);

    //  The first bit of a byte as a drive frames the track, reading around it
    //  once first, since the track's first bit can be inside a byte.
    static size_t  FindByteStart (std::span<const uint8_t> bits);

    //  Whether each byte is a sync byte outside the sectors' data. A capture
    //  can have zero bits after $FF bytes of data, which then look like sync
    //  bytes.
    void  FindSyncs   (std::vector<bool> & outSyncs) const;

    //  The longest run of sync bytes (FindSyncs), which may wrap past the end:
    //  its first byte and length. False for none. A run right ahead of a data
    //  prolog is passed over: sync bytes added there would push a sector's
    //  data field past where a reader looks for it after the address field,
    //  as they did to one sector of each of Ultima I's tracks.
    bool  FindSyncRun (size_t & outAt, size_t & outLength) const;

    //  Whether a position is one a plan's arcs and erases are written over.
    static bool  IsInPlan (const RawWriteArcPlan & plan, int position);

    //  A plan's erases and its arcs added to the tracks, in their place.
    static void  AddPlan  (const RawWriteArcPlan & plan, std::vector<RawWriteTrack> & ioTracks);

    //  A quarter-track position as a track number: 3, 2.25 or 2.5.
    static std::string  FormatPosition (int position);

    //  One sentence for the positions skipped for one reason, or none.
    static std::string  DescribeReason (const std::vector<int> & positions, const char * pszOne, const char * pszMany);

    //  The part of a stream's chunks found in either neighbor, 0 to 1, of
    //  those with minValues different bytes or more, and how many there are.
    static double  GetSharedPart      (const RawWriteStream & stream, const RawWriteStream * below, const RawWriteStream * above, size_t minValues, size_t & outChunks);

    //  Whether a whole track is the edge of the half track beside it: most of
    //  it is in the half track, and so is some of its data, if it has any.
    static bool    IsHalfTrackEdge    (const RawWriteStream & track, const RawWriteStream * below, const RawWriteStream * above);

    //  Whether each byte of a track is readable and in neither track beside it.
    static void  FindOtherBytes  (const RawWriteStream & track, const RawWriteStream * below, const RawWriteStream * above, std::vector<bool> & outOther);

    //  From those bytes, whether over s_kOtherShare of a sector, or of the
    //  whole track, is different (HasOtherData, IsOtherTrack).
    static bool  HasOtherSector  (const RawWriteStream & track, const std::vector<bool> & other);
    static bool  IsMostlyOther   (const RawWriteStream & track, const std::vector<bool> & other);

    //  Whether each D5 AA of a quarter position, with the bytes after it, is in
    //  a track beside it (IsOffCenterRead).
    static bool  HasSectorStarts (const RawWriteStream & quarter, const RawWriteStream * below, const RawWriteStream * above);

    //  The bytes of a sector's field from its D5 AA prolog.
    size_t  GetSectorLength  (size_t prolog) const;

    //  Where the write's seam goes: the longest run of sync bytes when it has
    //  kSyncRun or more, with outSync set and outLength its length. A track
    //  packed too tightly for one, as Karateka's are, can have sector data
    //  right up to a prolog, so the seam goes at the first prolog of its
    //  densest group of D5 AA AA prologs, a sector boundary, with outLength 0.
    //  False for an empty stream.
    bool  FindSeam (size_t & outAt, size_t & outLength, bool & outSync) const;

    //  The cells a filler run has past the overlap it takes (FindFiller).
    static constexpr size_t  s_kFillerSlack = 8 * (kBitsPerByte + kSyncZeros);

    //  The most bytes from a filler run's end to the sync run after it.
    static constexpr size_t  s_kFillerSyncBytes = 16;

    //  The first byte of the longest run of one byte with a sync run soon
    //  after it, when it is long enough to take an overlap of `overlap`
    //  cells. False for none.
    bool  FindFiller (size_t overlap, size_t & outAt) const;

    //  Whether a sync run starts within s_kFillerSyncBytes of `at`, with no
    //  data prolog ahead of it.
    bool  IsSyncRunSoonAfter (size_t at) const;

    //  Whether a byte is in a sector's data field.
    bool  IsInDataField (size_t at) const;

    //  The bytes between a data prolog and the end of its field's data, on a
    //  13-sector disk, a 16-sector one, or a track with shorter fields.
    size_t  GetDataLength (size_t prolog) const;

    //  Whether a data prolog follows a 13-sector disk's address prolog.
    bool  IsThirteenSectorField (size_t prolog) const;

    //  The stream turned to its seam and fitted to a turn of `cells`.
    void  FitAtSeam (size_t cells, size_t bestAt, size_t bestRun, bool sync, bool cutEnd, RawWriteFit & outFit);

    //  Whether a byte is a self-sync byte: one with one or two zero bits after
    //  it. Most disks use $FF; Ultima III's gaps are runs of 10-bit $D7.
    bool  IsSyncByte (size_t at) const { return zeros[at] >= 1 && zeros[at] <= kSyncZeros; }

    //  Whether a data prolog starts at a byte: D5 AA AD, or a D5 AA B5 with
    //  Ultima IV's data after it.
    bool  IsDataProlog (size_t at) const;
};





//  A track's part in the write of a fat track, one stream that covers two or
//  more whole tracks (FatTrackWrite).
enum class FatTrackPart
{
    None,
    Erase,          // a turn with no flux changes
    Ring,           // the fat track's one stream, at its middle
    LeftOut,        // the first track of a fat track of three or more whole tracks, which are written separately
};





//  A track of a raw image to write, at its quarter-track position.
struct RawWriteTrack
{
    int                                     position         = 0;
    RawWriteStream                          stream;
    bool                                    isErase          = false;    // sync bytes in place of a whole track beside a half track (DropOffCenterReads), or before a plan's arcs
    bool                                    hasVariedBitRate = false;    // a flux track with a bit rate that varies along it, written at one bit rate
    std::shared_ptr<const RawWriteArcPlan>  plan;                // the arcs written from this position on, in place of a stream
    FatTrackPart                            fatPart          = FatTrackPart::None;
    int                                     fatFirst         = 0;        // the whole tracks a Ring or LeftOut fat track covers
    int                                     fatLast          = 0;
    bool                                    isMostlyCopy     = false;    // a quarter position with most of its data in the whole tracks beside it, written because some of it isn't
};
