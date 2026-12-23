#pragma once

#include "Pch.h"

#include "CassoLink/Session/CaptureTurn.h"

class CassoLinkHost;
class DiskImage;
struct CaptureTiming;
enum class DiskFieldKind;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCapture
//
//  A raw capture of a 5.25" disk over the link, as a WOZ 2 image, by the
//  capture module. Each whole track is read kWholeReads times. The other
//  quarter-track positions between two whole tracks are read only when one
//  of the two isn't a standard track (IsStandardTrack): a head between two
//  standard tracks reads one of them, and data written between them would
//  have damaged both. A whole track a //c reads is given more reads to count
//  its zero bits (ReadZeroBits) unless it is plain (IsPlainTrack). A position not read has the TMAP entry a standard disk
//  has: a quarter track its nearer whole track's stream, a half track none.
//
//  A position that is read is read once: when its revolution is the whole
//  track's below or above it, its TMAP entry is that track's stream; when it
//  has a separate stream, as a half track of a protected disk has, it is
//  read kWholeReads times too; and when it doesn't repeat, it has no stream.
//  When those reads are the track beside it with a weaker signal
//  (TrackCrosstalk), its TMAP entry is that track's stream.
//
//  A stream is the first read's revolution, and every other revolution of
//  every read is aligned to it with bytes more or fewer allowed, as a write
//  splice's partial bytes are framed differently on each pass. A byte that
//  two alignments put in a longer stretch of differences is written as
//  eight zero bits, which a WOZ reader reads as random bits. A stream with
//  a read none of whose revolutions aligns is written as the first read is
//  and listed as unstable.
//
//  A whole track's reads mark each byte followed by zero bits at 8 cycles,
//  12 and 8 again (Capture.s). How often a mark is set depends on the
//  controller: a Disk II sets one at 8 cycles on a byte with no zero bits
//  after it about one time in a hundred, and a //c's IWM about one time in
//  four. So the track's bytes that aren't FF set the baseline, and each run
//  of FF, which a run of sync bytes is, is counted from its marks pooled
//  against it (CountZeros).
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkCapture
{
public:
    static constexpr int     kWholeReads       = 3;
    static constexpr int     kTracks           = 35;
    static constexpr int     kLastPosition     = (kTracks - 1) * 4;
    static constexpr size_t  kAlignBytes       = 64;
    static constexpr size_t  kSameShare        = 33;

    //  The reads of a quarter-track position.
    //  The reads of a quarter-track position. With syncFrom a position, not
    //  -1, the first read started s_kSyncCycles after syncMarker passed there;
    //  with syncFrom the position itself, the second read started
    //  s_kSelfSyncCycles after syncMarker, from the first read, passed.
    struct Position
    {
        int                             position       = 0;
        std::vector<std::vector<Byte>>  reads;
        std::vector<Byte>               delays;   // each read's: 0 for 8 cycles, 1 for 12
        int                             syncFrom       = -1;
        std::vector<Byte>               syncMarker;
        bool                            writeProtected = false;   // a read found the disk write-protected
    };

    //  The delays of a whole track's reads.
    static constexpr Byte    kWholeDelays[kWholeReads] = { 0, 1, 0 };

    //  The delay of the reads a //c's whole track is given after those: 2,
    //  for 10 cycles. A track gets kZeroBitReads of them, once or twice.
    static constexpr Byte    kZeroBitDelay = 2;
    static constexpr int     kZeroBitReads = 8;

    struct Result
    {
        std::vector<Byte>      woz;
        std::vector<int>       unstable;          // positions with a read that doesn't align
        std::vector<int>       weak;              // positions with bytes that differ between reads
        std::vector<int>       streams;           // positions with a stream, in order
        std::vector<int>       leftOut;           // whole tracks with data, but no stream (HasData)
        int                    betweenRead  = 0;  // positions between whole tracks that were read
        int                    betweenTotal = 0;  // and all of them
        int                    reads        = 0;
        double                 diskMs       = 0.0;
        double                 lineMs       = 0.0;
        size_t                 sentBytes    = 0;  // the encoded bytes over the line
        size_t                 storedBytes  = 0;  // and the bytes they decoded to
        std::vector<Position>  positions;         // every read, for SerializeReads
        bool                   synchronized = false;  // every whole track placed relative to track 0

        //  The drive's revolution as TimeRevolution timed it, 0 when it wasn't,
        //  and whether the disk is write-protected, which the WOZ's INFO has.
        double                 revolutionCycles = 0.0;
        bool                   writeProtected   = false;

        //  Each sector taken whole from another read (RepairProlog), as its
        //  position and sector number.
        std::vector<std::pair<int, int>>  replaced;

        //  The capture module's version from its header, 0 for an image
        //  built from saved reads.
        Byte                   captureModule = 0;
    };

    //  Where a capture is: the position of its last read, that read's number
    //  and the reads the position has, the pass (1 for the whole tracks, 2
    //  for the positions between them), the share of the reads done, and the
    //  seconds left at the pace so far, -1 before there is a pace.
    struct Progress
    {
        int     position    = 0;
        int     read        = 0;
        int     reads       = 0;
        int     pass        = 1;
        int     percent     = 0;
        double  secondsLeft = -1.0;
    };

    using ProgressFn = std::function<void (const Progress & progress)>;
    using StopFn     = std::function<bool()>;

    //  Every position from 0 to the last whole track's, `lastTrack` for a
    //  shorter capture. `stop` is called before each read, and a true from it
    //  ends the capture with ERROR_CANCELLED.
    static HRESULT  Capture  (CassoLinkHost & host, Byte drive, std::span<const Byte> module, const std::string & imageDate,
                              const ProgressFn & progress, Result & outResult, int lastTrack = kTracks - 1, const StopFn & stop = StopFn());

    static HRESULT  BuildWoz (const std::vector<Position> & positions, int lastPosition, const std::string & imageDate, Byte drive, Result & outResult);

    //  The META values that identify what made a captured image: the Casso
    //  version and the commit it was built from, and the link program's and
    //  the capture module's versions. The second is empty when the module's
    //  version is 0, for an image built from saved reads.
    static std::string  FormatBuild        ();
    static std::string  FormatLinkVersions (Byte captureModule);

    //  An earlier capture's reads of the same disk added after the reads
    //  each position has, so a WOZ built from them has both captures' reads
    //  to take each byte and sector from. A position only the earlier capture
    //  read is added whole.
    static void     MergeReads (std::vector<Position> & ioPositions, const std::vector<Position> & earlier);

    //  A capture's reads as a file, so a WOZ can be built from them again:
    //  "CRAW", a version, then each position, its reads and each read's delay
    //  and bytes, little-endian. Parsing fails with ERROR_INVALID_DATA for
    //  any other file.
    static void     SerializeReads (const std::vector<Position> & positions, std::vector<Byte> & outFile);
    static HRESULT  ParseReads     (std::span<const Byte> file, std::vector<Position> & outPositions);

    //  What a capture marked, for a manifest row: weak 3, 11; replaced 1.3;
    //  differs 32; left out 22, with a track as its number and a replaced
    //  sector as its track and sector. Empty with nothing marked.
    static std::string  FormatMarks (const Result & result);

    //  Whether a whole track's reads are a standard 16-sector or 13-sector
    //  track: a stream with every sector's address field for the track, its
    //  checksum right.
    static bool     IsStandardTrack (const Position & position);

    //  The RW18 sectors of a revolution whose address field's check value is
    //  right and whose data field decodes with a good checksum, each sector
    //  number counted once.
    static int      CountRw18Sectors (std::span<const Byte> revolution);

    //  Whether a whole track's stream decodes fewer sectors than one
    //  revolution of the track's first read.
    static bool     HasLostSectors  (const Position & position, std::span<const Byte> stream);

    //  Whether a whole track a //c's IWM read is plain, judged from its
    //  first kWholeReads reads alone: each has a revolution with an address
    //  field for every sector of a 16-sector or a 13-sector track, its
    //  checksum right and ending DE AA, a data field after it that decodes
    //  and ends DE AA, and gaps of at most s_kPlainJunk bytes after a
    //  field's epilog and then s_kPlainSyncs sync bytes or more; and the
    //  reads have the same data fields. A gap can have a run of sync bytes
    //  before those bytes too, as the gap a format ends in has
    //  (IsPlainGap), when the reads mark that run as sync bytes
    //  (AreEarlierMarked). A 13-sector track's gap before sector 0 can have
    //  the bytes an earlier format left, and its reads settle its sync
    //  bytes' zero bits (CountPlainZeros). Such a track is given no more
    //  reads, and its stream is its first read's revolution. Only bytes of
    //  a gap's junk can be weak: those the whole reads' stream marks weak
    //  (MakePlainStream).
    static bool     IsPlainTrack    (const Position & position);

    //  The share of a byte's catches at 10 cycles from which it is counted
    //  with two zero bits after it, for a track whose sync bytes have
    //  `syncSet` marks in `syncRead` catches there; and whether `set` marks
    //  in `read` catches are near enough a cutoff to read the track again.
    static double   GetTwoZeroBitCutoff (double syncSet, double syncRead);
    static bool     IsShareNearCutoff   (int set, int read, double cutoff);

    //  Whether the run of FF of `count` bytes from `first`, which can cross
    //  the end of a revolution, is a sector's data, not sync bytes (FitGap).
    static bool     IsDataRun (std::span<const Byte> bytes, std::span<const uint8_t> zeros, size_t first, size_t count);

    //  The zero bits after each weak byte changed by one at a time, each
    //  weak byte in turn, until ioMissing bits are added, or taken away when
    //  it is negative, or no weak byte can change: each has 0 to UINT8_MAX.
    //  ioMissing is left with the bits that couldn't be fitted (FitGap).
    static void     FitWeakZeros (const std::vector<bool> & weak, std::vector<uint8_t> & ioWeakZeros, ptrdiff_t & ioMissing);

    //  The first s_kSharedBytes bytes of `whole`, from a byte a multiple of
    //  s_kSharedStep in, with s_kSharedValues values or more, that are once
    //  in a revolution of `other`, which can wrap past its end: the byte of
    //  each they start at. High bits are ignored. False when none are. Two
    //  positions a half track apart read the same sector at the same angle,
    //  so this lines them up (PlaceTracks).
    static bool     FindSharedBytes (std::span<const Byte> whole, std::span<const Byte> other, size_t & outWhole, size_t & outOther);

    //  The bytes of a position's stream whose zero bits more reads would
    //  settle (CountZeros), 0 when it has no stream.
    static size_t   CountUnsure         (const Position & position);

    //  Removes from a read's windows, each its place in the read and in a
    //  revolution of `length` bytes, every run found far from where the
    //  windows before and after it are (AnchorRead).
    static void     DropLoneHits        (size_t length, std::vector<std::pair<size_t, size_t>> & ioHits);

    //  Removes from the windows of one revolution of a read, in the read's
    //  order, those that can't be at their place in the revolution
    //  (AnchorRead).
    static void     DropMisplacedHits   (std::vector<std::pair<size_t, size_t>> & ioHits);

    //  The drive's revolution in the Apple's cycles, timed on track 0 by the
    //  capture module. 0 when track 0 has no marker to time it by, as a blank
    //  disk's hasn't, or the drive has no disk.
    static HRESULT  TimeDrive (CassoLinkHost & host, Byte drive, std::span<const Byte> module, double & outCycles);

    //  A position's revolution in cycles from its reads, as TimeDrive takes
    //  them: 0 when its second read didn't wait on a marker from its first.
    static double   TimeTrack (const Position & position);

    //  One read of track 0, for whether a drive whose track 0 has no sectors
    //  has a disk: a revolution that repeats from a window of varied bytes
    //  (FindReference), which an empty drive's noise doesn't. Empty when the
    //  read doesn't repeat. outSame is set when the revolution aligns with
    //  `previous`, one this returned before, but for one byte in
    //  s_kProbeShare, as a weak or unformatted stretch reads differently
    //  each time.
    static HRESULT  ProbeRevolution (CassoLinkHost & host, Byte drive, std::span<const Byte> module, std::span<const Byte> previous, std::vector<Byte> & outRevolution, bool & outSame);

    //  One read each of track 0, DOS's catalog track and CP/M's directory
    //  track, for whether a disk has anything written on it before a whole
    //  capture. outHasData is set when any of them repeats.
    static HRESULT  ProbeHasData    (CassoLinkHost & host, Byte drive, std::span<const Byte> module, bool & outHasData);

private:
    struct Stream
    {
        int                   position   = 0;
        size_t                start      = 0;    // the first read's byte the revolution starts at
        std::vector<Byte>     bytes;             // one revolution, as the first read has it
        std::vector<bool>     weak;
        std::vector<uint8_t>  zeros;             // the zero bits after each byte
        std::vector<uint8_t>  bits;
        std::vector<size_t>   starts;            // each byte's first bit in bits
        std::vector<int>      replaced;          // the sectors taken whole from another read
        std::vector<uint8_t>  weakZeros;         // the zero bits after a weak byte's eight, for a stretch read as noise
        bool                  noisy      = false; // aligned as a track with a stretch read as noise (AlignNoisy)
        size_t                unsure     = 0;    // the bytes whose zero bits more reads would settle (CountZeros)
        size_t                unsureData = 0;    // and those in a data field
        bool                  quiet      = false; // the reads mark bytes as a Disk II does, not as a //c's IWM does (IsQuiet)
        std::vector<int>      timed;             // each byte's zero bits from the moments the reads caught it, -1 unknown (TimeZeros)
        bool                  placed     = true;  // `start` is known: the first read aligns to the revolution
        bool                  separate   = false; // a half track read kWholeReads times, which IsSameStream isn't used for (FindWholeTrack)
    };

    //  The marks of each byte, at 8, at 12 and at 10 cycles: the count set
    //  and the count read.
    struct Marks
    {
        std::vector<int>  set[3];
        std::vector<int>  read[3];
    };

    //  A revolution of a read aligned to a stream (Align).
    struct Alignment
    {
        size_t             read   = 0;
        size_t             from   = 0;
        size_t             differ = 0;
        std::vector<int>   map;
        std::vector<bool>  stretch;
    };

    //  A read's revolution as a plain track's (ReadPlainTurn): its sectors'
    //  format, each sector's data field, the sync bytes that end each gap,
    //  and each gap's junk and its first byte's place, the gap after sector
    //  n's address field at 2n and after its data field at 2n + 1.
    struct PlainTurn
    {
        size_t                          start = 0;
        DiskFieldKind                   kind  = {};
        std::vector<Byte>               revolution;
        std::vector<std::vector<Byte>>  sectors;
        std::vector<bool>               syncs;
        std::vector<bool>               earlier;
        std::vector<std::vector<Byte>>  junk;
        std::vector<size_t>             junkAt;
    };

    //  A capture's state between its reads.
    struct Run
    {
        CassoLinkHost          & host;
        Byte                     drive;
        std::span<const Byte>    module;
        const ProgressFn       & progress;
        Result                 & result;
        ULONGLONG                started        = 0;
        int                      done           = 0;
        int                      planned        = 0;
        int                      pass           = 1;
        bool                     isIwm          = false; // a //c read a whole track (NeedsZeroBitReads)
        int                      percent        = 0;
        bool                     writeProtected = false;
        StopFn                   stop;
        int                      position       = 0;     // the position last read
        int                      tracks         = 0;     // the whole tracks to read
        int                      tracksDone     = 0;
        int                      trackReads     = 0;     // the reads of the whole tracks done
        int                      gaps           = 0;     // the positions between tracks to read, as far as known
        int                      gapsDone       = 0;
        int                      gapReads       = 0;     // the reads of the positions between tracks done
        CaptureTurn              turn;                   // the stored turn of the module for a language card
    };

    static int                  EstimateReadsLeft (const Run & run);

    static HRESULT              ReadOnce          (Run & run, int position, Byte delay, int read, int reads, Byte syncPosition, std::span<const Byte> marker, std::vector<Byte> & outBytes, bool & outMissed);
    static HRESULT              ReadPosition      (Run & run, int position, int reads, Position & outPosition);
    static HRESULT              ReadMore          (Run & run, int reads, Position & ioPosition, bool zeroBits = false);
    static bool                 NeedsZeroBitReads (const Position & position);
    static HRESULT              ReadZeroBits      (Run & run, Position & ioPosition);
    static bool                 IsUnsure          (const Position & position, bool isStandard);
    static bool                 IsTimed           (const Position & position);
    static HRESULT              ReadUnsure        (Run & run, bool isStandard, Position & ioPosition);
    static HRESULT              ReadUnsettled     (Run & run, Position & ioPosition);
    static bool                 IsUnsettled       (const Position & position);
    static HRESULT              Analyze           (Run & run, const std::function<void()> & work);
    static void                 FindMarker        (const std::vector<Byte> & revolution, std::vector<Byte> & outMarker);
    static void                 PlaceTracks       (const std::vector<Position> & positions, const std::map<int, Stream> & streams, double revolution, std::map<int, size_t> & outRotations, bool & outSynchronized);
    static double               TimeRevolution    (const std::vector<Position> & positions, const std::map<int, Stream> & streams);
    static size_t               GetBitOffset      (const Stream & stream, size_t byte);
    static void                 Write32           (std::vector<Byte> & bytes, size_t at, uint32_t value);
    static bool                 CollectMarks      (const Position & position, Stream & outStream, Marks & outMarks, bool & outUnstable, bool tolerant);
    static void                 CollectParts      (const Position & position, const std::vector<Byte> & stream, const std::vector<Alignment> & alignments, Marks & ioMarks);
    static void                 CountPart         (std::span<const Byte> bytes, const std::vector<Byte> & stream, ptrdiff_t mine, ptrdiff_t at, int step, Marks & ioMarks);
    static bool                 AlignStream       (const Position & position, Stream & outStream, std::vector<Alignment> & outAlignments, bool & outUnstable);
    static bool                 AlignNoisy        (const Position & position, Stream & outStream, std::vector<Alignment> & outAlignments, bool & outUnstable);
    static bool                 FindNoisyStart    (std::span<const Byte> read, size_t & outStart, size_t & outLength);
    static void                 AnchorRead        (std::span<const Byte> ring, const std::unordered_map<uint64_t, size_t> & places, size_t read,
                                                   std::span<const Byte> bytes, bool allowPart, std::vector<Alignment> & ioAlignments);
    static bool                 CanFollow         (const std::pair<size_t, size_t> & before, const std::pair<size_t, size_t> & after);
    static bool                 MapAnchored       (std::span<const Byte> ring, std::span<const Byte> bytes, const std::vector<std::pair<size_t, size_t>> & hits, Alignment & outAlignment);
    static void                 MapGap            (std::span<const Byte> ring, std::span<const Byte> bytes, size_t first, size_t end, Alignment & ioAlignment);
    static bool                 TryMapInside      (std::span<const Byte> ring, std::span<const Byte> bytes, size_t from, size_t to, int after, Alignment & ioAlignment, size_t & outSplit);
    static void                 MarkDiffering     (std::span<const Byte> ring, std::span<const Byte> bytes, size_t from, size_t to, int before, int after, Alignment & ioAlignment);
    static bool                 FindSameBits      (std::string_view mine, const std::vector<std::pair<std::string_view, size_t>> & windows, size_t & ioMine, size_t & ioTheirs);
    static std::string          UnpackBits        (std::span<const Byte> bytes);
    static size_t               CountSameBits     (std::span<const Byte> a, std::span<const Byte> b, bool fromEnd);
    static uint64_t             HashWindow        (std::span<const Byte> bytes, size_t at);
    static void                 FitNoise          (const Position & position, const std::vector<Alignment> & alignments, Stream & ioStream);
    static void                 AlignAll          (const Position & position, const std::vector<Byte> & revolution, std::vector<Alignment> & outAlignments, bool & outUnstable);
    static void                 MakeConsensus     (const Position & position, const std::vector<Byte> & revolution, const std::vector<Alignment> & alignments, std::vector<Byte> & outAgreed);
    static void                 FindDiffering     (const Position & position, const std::vector<Byte> & revolution, const std::vector<Alignment> & alignments,
                                                   std::vector<std::pair<size_t, size_t>> & outStretches);
    static bool                 TryGetVersion     (const Position & position, const std::vector<Byte> & revolution, const Alignment & alignment, size_t before, size_t after,
                                                   std::vector<Byte> & outBytes);
    static void                 MarkRandom        (const Position & position, const std::vector<Byte> & revolution, const std::vector<Alignment> & alignments, std::vector<bool> & ioWeak);
    static bool                 FindReference     (std::span<const Byte> read, size_t & outStart, size_t & outLength);
    static size_t               FindFramed        (std::span<const Byte> read, size_t limit);
    static size_t               FindLength        (std::span<const Byte> read);
    static size_t               FindRepeat        (std::span<const Byte> read, size_t & outAt);
    static size_t               FindRepeatAt      (std::span<const Byte> read, size_t at, size_t from, size_t to);
    static size_t               CountDiffer       (std::span<const Byte> a, size_t aAt, std::span<const Byte> b, size_t bAt, size_t limit);
    static bool                 IsUnique          (std::span<const Byte> read, size_t start, size_t length);
    static std::vector<size_t>  FindAnchors       (std::span<const Byte> revolution, std::span<const Byte> read);
    static bool                 Align             (std::span<const Byte> revolution, std::span<const Byte> read, size_t from,
                                                   std::vector<int> & outMap, size_t & outDiffer, std::vector<bool> & outStretch);
    static std::vector<bool>  FindAddressEndings   (std::span<const Byte> revolution);
    static std::vector<bool>  FindAddressBodies    (std::span<const Byte> revolution);
    static bool               IsAddressFieldAt     (std::span<const Byte> revolution, size_t at);
    static bool               IsAddressPrologAt    (std::span<const Byte> revolution, size_t at);
    static void               MarkProtectedEndings (const std::vector<Byte> & bytes, const std::vector<int> & differing, std::vector<bool> & ioWeak);
    static bool               HasUnreadableZeros   (Byte value);
    static std::vector<bool>  FindProtectedEndings (const std::vector<Byte> & bytes);
    static void               KeepSteadyBytes      (const Position & position, const std::vector<Alignment> & alignments, std::vector<Byte> & ioBytes, std::vector<bool> & ioWeak);
    static void               CountEndingZeros     (const std::vector<Byte> & bytes, const std::vector<bool> & weak, const Marks & marks, std::vector<uint8_t> & ioZeros);
    static int                CountSectors         (std::span<const Byte> revolution, int track, bool & outThirteen, int & outAddressed);
    static bool               HasEverySector       (std::span<const Byte> revolution, int track);
    static bool               IsCrosstalk          (std::span<const Byte> revolution, int position);
    static bool               HasData              (const Position & position);
    static void                 CountZeros     (const std::vector<Byte> & bytes, const std::vector<bool> & weak, const Marks & marks, const std::vector<int> & timed, bool fine,
                                                std::vector<uint8_t> & outZeros, size_t & outUnsure, size_t & outUnsureData);
    static void         TimeZeros          (const Position & position, const std::vector<Byte> & bytes, const std::vector<Alignment> & alignments, std::vector<int> & outZeros);
    static bool         IsAboveBase        (double set, double read, double base);
    static uint8_t      CountByteZeros     (const Marks & marks, size_t at, const double (&base)[2]);
    static uint8_t      CountZeroBits      (const std::vector<Byte> & bytes, const Marks & marks, size_t at, double cutoff);
    static bool         IsNearCutoff       (const std::vector<Byte> & bytes, const Marks & marks, size_t at, double cutoff);
    static bool         IsZeroBitCandidate (const Marks & marks, size_t at);
    static bool         IsMarkedOften      (int set, int read, double base);
    static bool         IsQuiet            (const std::vector<Byte> & bytes, const std::vector<bool> & weak, const Marks & marks);
    static bool         IsFourAndFourRun   (const std::vector<Byte> & bytes, size_t first, size_t end, bool either);
    static bool         MakeStream         (const Position & position, Stream & outStream, bool & outUnstable, bool tolerant = false, bool raw = false);
    static bool         BuildStream        (const Position & position, Stream & outStream, bool & outUnstable, bool tolerant);
    static bool         BuildFrom          (const Position & position, Stream & outStream, bool & outUnstable, bool tolerant);
    static bool         ChooseReference    (const Position & position, Position & outChosen);
    static void         CollectAligned     (const Position & position, std::set<size_t> & outAligned);
    static bool         IsWholeRead        (const Position & position, size_t read);
    static bool         MakePlainStream    (const Position & position, Stream & outStream);
    static bool         CheckPlainReads    (const Position & position, uint8_t & outSyncZeros);
    static uint8_t      CountPlainZeros    (const Position & position, std::span<const PlainTurn> turns);
    static bool         AreEarlierMarked   (const Position & position, std::span<const PlainTurn> turns);
    static bool         IsRawNearLength    (size_t rawLength, size_t plainLength);
    static bool         FindRawShift       (const Stream & raw, const std::vector<Byte> & plain, const std::vector<Byte> & junk, size_t junkAt, int & outShift);
    static void         CutToWholeReads    (const Position & position, Position & outFirst);
    static bool         ReadPlainTurn      (std::span<const Byte> read, int track, PlainTurn & outTurn);
    static bool         IsPlainGap         (std::span<const Byte> bytes, size_t from, size_t to, size_t length, size_t mostJunk, PlainTurn & ioTurn, size_t gap);
    static uint64_t     HashReads          (const Position & position, bool tolerant, bool raw);
    static int          FindWholeTrack     (const std::map<int, Stream> & streams, const std::vector<int> & unstable, int position);
    static void         RemoveNotes        (int position, Result & ioResult);
    static bool         IsSameStream       (std::span<const Byte> a, std::span<const Byte> b);
    static size_t       FindDataField      (std::span<const Byte> bytes, size_t at, DiskFieldKind kind);
    static bool         RepairFields       (const Position & position, std::vector<Byte> & ioRevolution);
    static bool         RepairProlog       (const Position & position, std::vector<Byte> & ioRevolution, std::vector<int> & outSectors);
    static std::string  DescribeResult     (const Result & result, Byte drive);
    static bool         IsAddressAt        (std::span<const Byte> bytes, size_t at, DiskFieldKind kind);
    static size_t       FindNextField      (std::span<const Byte> bytes, size_t at);
    static void         UniteSyncZeros     (std::map<int, Stream> & ioStreams);
    static bool         FindGap            (const Stream & stream, size_t & outFirst, size_t & outEnd);
    static void         FitGap             (Stream & ioStream, double bits);
    static void         FindGapMarker      (const std::vector<Byte> & revolution, std::vector<Byte> & outMarker);
    static void         ToBits             (const Stream & stream, std::vector<uint8_t> & outBits, std::vector<size_t> & outStarts);

    //  A read of a drive that didn't return a nibble.
    static inline const HRESULT  s_kNoDisk = HRESULT_FROM_WIN32 (ERROR_NOT_READY);

    static constexpr Byte    s_kSyncByte      = 0xFF;
    static constexpr size_t  s_kMaxZeros      = 2;
    static constexpr size_t  s_kReadableZeros = 3;   // zero bits in a row a drive reads as zeros; the MC3470 makes up bits after that

    //  The zero bits a sync byte may have, which a controller reads alike up
    //  to three, and the sync bytes in a row that make a track's gap.
    static constexpr uint8_t  s_kMaxSyncZeros = 3;
    static constexpr size_t   s_kGapSyncs     = 32;
    static constexpr size_t   s_kResyncBytes  = 8;
    static constexpr size_t   s_kUnitedRun    = 5;     // the FF in a row whose zero bits UniteSyncZeros makes the same

    //  The range of revolution lengths for FindLength, and its sample; the
    //  step between FindReference's starts, the values a start's bytes
    //  must have, so a run of sync bytes, which repeats at any length, isn't
    //  one, and the bytes of a start or a window that may differ where it
    //  repeats; and the step between FindAnchors' windows, and the drift a
    //  write splice between two places can add.
    static constexpr size_t  s_kShortestRevolution = 4800;
    static constexpr size_t  s_kLongestRevolution  = 7000;
    static constexpr size_t  s_kSampleBytes        = 4096;
    static constexpr size_t  s_kSampleStep         = 3;
    static constexpr size_t  s_kSampleDrift        = 2;
    static constexpr size_t  s_kNoiseShare         = 4;
    static constexpr size_t  s_kStartStep          = 13;    // prime and short, to fall on every part of a sector in turn
    static constexpr size_t  s_kAnchorValues       = 8;
    static constexpr size_t  s_kAnchorMismatch     = 2;
    static constexpr size_t  s_kLooseMismatch      = 8;     // for a track whose every window with several values has bytes read as noise
    static constexpr size_t  s_kExactBytes         = 8;     // a start's first bytes, which repeat exactly
    static constexpr size_t  s_kWindowStep         = 997;
    static constexpr size_t  s_kWindowDrift        = 8;
    static constexpr size_t  s_kFramingSyncs       = 4;     // the sync bytes in a row that frame a read's bytes as on the disk

    //  A track with a stretch the drive reads as noise: its shortest
    //  revolution, as noise is read in fewer bytes than data is, and FNV-1a's
    //  constants for the windows it is aligned by.
    static constexpr size_t    s_kShortestNoisy  = 4000;
    static constexpr uint64_t  s_kFnvBasis       = 14695981039346656037ull;
    static constexpr uint64_t  s_kFnvPrime       = 1099511628211ull;
    static constexpr int       s_kNoiseBits      = 7;      // the bits after a noise byte's first, read at random
    static constexpr size_t    s_kCrosstalkShare = 4;      // a half track's stream weak in more than one byte in this many is read across two tracks
    static constexpr size_t    s_kInsideStep     = 16;     // the step between the windows a gap is searched for inside (TryMapInside)
    static constexpr size_t    s_kInsideDrift    = 200;    // and how far from its place a window is looked for
    static constexpr size_t    s_kSameBits       = 64;     // the bits in a row a read has the same as the revolution where it doesn't differ (MarkDiffering)
    static constexpr size_t    s_kSkipLook       = 8;      // the bits after a zero bit only one framing has that must be the same to pass over it
    static constexpr size_t    s_kRandomPasses   = 3;      // the revolutions that must each read a stretch otherwise for it to be random

    //  Align's allowance of bytes more or fewer, the share of a revolution
    //  that may differ, and the longest stretch of differences a write splice
    //  has; and the alignments that must put a byte in a longer one for it to
    //  be weak.
    static constexpr size_t  s_kBand               = 24;
    static constexpr size_t  s_kAlignShare         = 12;
    static constexpr size_t  s_kSpliceBytes        = 16;
    static constexpr size_t  s_kEndingBytes        = 2;      // where DE AA is: read before a write starts, so no splice falls there
    static constexpr size_t  s_kAddressNibbles     = 8;      // volume, track, sector and checksum, two 4-and-4 nibbles each
    static constexpr int     s_kPartSkip           = 24;     // the bytes a part turn's read and the stream can differ by at one place, at most
    static constexpr int     s_kPartSame           = 8;      // the bytes that pair up, past one a part turn's read has more or fewer
    static constexpr int     s_kEndingMarks        = 2;      // the reads at 8 cycles that mark an ending's byte, at least, to count its zero bits
    static constexpr uint8_t s_kEndingZeros        = 2;
    static constexpr size_t  s_kEndingFieldShare   = 2;      // one address field in this many, at least, has a marked ending for any to count
    static constexpr size_t  s_kProbeShare         = 4;
    static constexpr int     s_kWeakReads          = 2;
    static constexpr int     s_kSteadyReads        = 3;      // the reads of a lone weak byte's most common value, at least, for KeepSteadyBytes
    static constexpr int     s_kSteadyShare        = 2;      // how many times as often as the next value it is read, at least
    static constexpr size_t  s_kConsensusGap       = 4;
    static constexpr Byte    s_kStepPair           = 1;
    static constexpr Byte    s_kStepFewer          = 2;
    static constexpr Byte    s_kStepMore           = 3;

    //  CountZeros: the shortest run of FF counted as sync bytes on a track read
    //  more than kWholeReads times, the share of
    //  marks at 12 cycles for three zero bits, and how far above the baseline
    //  a run's share must be.
    static constexpr size_t  s_kShortestRun        = 3;
    static constexpr size_t  s_kPooledRun          = 2;        // the shortest run counted as sync bytes on a track read only kWholeReads times
    static constexpr size_t  s_kFourAndFourBytes   = 4;        // the 4-and-4 bytes on each side of a run of FF that make it a 4-and-4 field's data
    static constexpr double  s_kThreeZeroShare     = 0.8;
    static constexpr double  s_kMinimumGain        = 0.05;
    static constexpr double  s_kDeviations         = 3.0;
    static constexpr double  s_kMinimumReads       = 4.0;
    static constexpr double  s_kChanceBytes        = 1000.0;   // the bytes in which a byte's marks may be set by chance once
    static constexpr double  s_kQuietBase          = 0.05;     // the baseline below which a byte's marks can settle its zero bits; a Disk II's is about 0.01 and a //c's about 0.1
    static constexpr size_t  s_kUnsureBytes        = 4;        // the unsure bytes that have a whole track read again
    static constexpr int     s_kTimingReads        = 9;        // and the reads it is given
    static constexpr int     s_kRereads            = 2;        // the times a whole track whose reads don't settle its stream is read kWholeReads more times (ReadUnsettled)

    //  A plain track (IsPlainTrack): its sectors, the bytes after a field's
    //  epilog that may be other than sync bytes, the sync bytes in a row that
    //  end each gap, and the zero bits written after each of those on a
    //  16-sector track.
    static constexpr size_t   s_kPlainSectors   = 16;
    static constexpr size_t   s_kPlainSectors13 = 13;
    static constexpr size_t   s_kPlainJunk      = 16;
    static constexpr size_t   s_kPlainSyncs     = 4;
    static constexpr uint8_t  s_kPlainSyncZeros = 2;
    static constexpr size_t   s_kPlainRawShift  = 1;

    //  CountPlainZeros: the share of a 13-sector track's sync bytes that
    //  the read at 12 cycles marks, at most with one zero bit after each and
    //  at least with two. Real disks measured 0.03 to 0.09 and 0.54 to 0.71.
    static constexpr double  s_kMostOneZeroSyncs  = 0.2;
    static constexpr double  s_kLeastTwoZeroSyncs = 0.4;

    //  AreEarlierMarked: the least share of a gap's earlier run of sync
    //  bytes that the reads at 8 cycles mark. A real //c marked nearly every
    //  sync byte of a CassoLink format's gap, and 1 in 15 of the FF bytes
    //  with no zero bits in Lode Runner's gaps.
    static constexpr double  s_kLeastEarlierMarked = 0.5;

    //  CountZeroBits: the marks at 10 cycles that count a zero bit after a
    //  byte, and the share of its catches there that count two on a track
    //  with too few catches of its sync bytes to set a cutoff from them.
    //  GetTwoZeroBitCutoff: the share of catches at 10 cycles that mark a
    //  byte followed by one zero bit, measured at 0.31 to 0.47 on emulated
    //  and real machines; the highest share it takes for the sync bytes and
    //  the lowest it takes as a two-zero-bit share, under 0.85 measured on
    //  an emulated //e; the lowest and highest cutoff, and the sync bytes'
    //  catches it needs.
    //  IsShareNearCutoff: how near the cutoff a byte's share is unsure, and
    //  the slack for a share that equals a value as a double can't.
    static constexpr int     s_kZeroBitMarks         = 2;
    static constexpr double  s_kTwoZeroBitShare      = 0.7;
    static constexpr double  s_kOneZeroBitShare      = 0.4;
    static constexpr double  s_kMostTwoZeroBitShare  = 0.99;
    static constexpr double  s_kLeastTwoZeroBitShare = 0.8;
    static constexpr double  s_kLowestCutoff         = 0.6;
    static constexpr double  s_kHighestCutoff        = 0.85;
    static constexpr double  s_kCutoffCatches        = 300.0;
    static constexpr double  s_kCutoffBand           = 0.05;
    static constexpr double  s_kShareSlack           = 1e-9;

    //  TimeZeros: the cycles between polls of the latch, and a mask of every
    //  moment a byte can be caught in them; the cycles a whole byte stays in
    //  the latch with no zero bits after it; the cycles from the second read
    //  of a byte to the next poll, marked or not (Capture.s keeps both paths
    //  the same length); and the bytes
    //  in a page of the capture's buffer, at whose end the loop is a cycle
    //  shorter.
    static constexpr int      s_kPollCycles    = 7;
    static constexpr uint8_t  s_kAllPhases     = 0x7F;
    static constexpr int      s_kHoldCycles    = 9;
    static constexpr int      s_kLoopTail      = 19;
    static constexpr int      s_kPageBytes     = 256;
    static constexpr int      s_kWaitCycles[]  = { 8, 12 };   // the second read of a byte, by a read's delay
    static constexpr int      s_kZeroCycles    = 4;           // a bit's cycles
    static constexpr int      s_kByteCycles    = 32;          // a byte's eight bits
    static constexpr int      s_kFitNeeded     = 2;           // the revolutions of s_kFitOf whose marks a byte's zero bits must fit
    static constexpr int      s_kFitOf         = 3;
    static constexpr size_t   s_kBeamWidth     = 16;          // the sequences of counts followed
    static constexpr double   s_kMissOdds      = 0.02;        // a mark that no moment of a catch fits
    static constexpr size_t   s_kCoveredNeeded = 3;           // the bytes of every s_kCoveredOf in a revolution that a read's widest part must span
    static constexpr size_t   s_kCoveredOf     = 4;
    static constexpr size_t   s_kGapRatio      = 2;           // how many times as many bytes one read can have between two windows as another (CanFollow)
    static constexpr size_t   s_kLoneFarOf     = 4;           // a lone window is dropped when its offset is this part of a revolution from its neighbors'

    //  A field's marks: D5 AA, then 96 for a 16-sector address field, B5 for
    //  a 13-sector one and AD for a data field. RDOS begins its address
    //  fields D4 AA B7. DOS ends a field DE AA.
    static constexpr Byte    s_kEpilog0       = 0xDE;
    static constexpr Byte    s_kEpilog1       = 0xAA;
    static constexpr size_t  s_kSharedBytes   = 32;       // the bytes FindSharedBytes matches
    static constexpr size_t  s_kSharedStep    = 16;       // the step between the starts FindSharedBytes tries
    static constexpr size_t  s_kSharedValues  = 8;        // the fewest values those bytes have, so they aren't filler
    static constexpr Byte    s_kProlog0       = 0xD5;
    static constexpr Byte    s_kProlog1       = 0xAA;
    static constexpr Byte    s_kAddress16     = 0x96;
    static constexpr Byte    s_kAddress13     = 0xB5;
    static constexpr Byte    s_kData          = 0xAD;
    static constexpr Byte    s_kRdosProlog0   = 0xD4;
    static constexpr Byte    s_kRdosAddress   = 0xB7;
    static constexpr Byte    s_kOtherProlog1  = 0xBB;      // a data field's, as Archon's D5 BB CF
    static constexpr size_t  s_kAddressValues = 8;      // volume, track, sector and checksum, two bytes each

    //  The bytes after an address field's prolog that its data field's prolog
    //  must start within; and the reads a pace is estimated after.
    static constexpr size_t  s_kDataWithin   = 48;
    static constexpr size_t  s_kNextWithin   = 600;     // the bytes after an address field its sector and the gap after it end within
    static constexpr size_t  s_kPrologBytes  = 3;
    static constexpr size_t  s_kDataSyncs    = 5;       // the sync bytes in a row, and the runs of them in a read, that noise doesn't have (HasData)
    static constexpr size_t  s_kDataRuns     = 2;
    static constexpr size_t  s_kNotedSectors = 8;       // the sectors taken from another read the notes list one by one
    static constexpr int     s_kPaceReads    = 3;

    static constexpr Byte    s_kReadsMagic[] = { 'C', 'R', 'A', 'W' };
    static constexpr Word    s_kReadsVersion = 3;

    //  The cycles from a marker's last byte to the first byte of a read that
    //  waited on it (Capture.s), as measured on Casso's //c; the cycles a bit
    //  takes; and the marker: an address field's prolog and its eight bytes.
    static constexpr double  s_kSyncCycles   = 50400.0;
    static constexpr double  s_kBitCycles    = 4.0;
    static constexpr size_t  s_kMarkerBytes  = 11;
    static constexpr int     s_kReadAttempts = 3;
    static constexpr DWORD   s_kBusyPollMs   = 200;     // Analyze's wait for a Ready, between checks that the work is done
    static constexpr DWORD   s_kSlowMs       = 5000;    // an analysis, or the wait after it, this long is logged

    //  The cycles from a marker's last byte to the first byte of a read of
    //  the same track that waited on it, with no step, as measured on Casso's
    //  //c (TimeRevolution), and how far a measured revolution may be from
    //  the track's bits at s_kBitCycles.
    static constexpr double  s_kSelfSyncCycles   = 25680.0;
    static constexpr double  s_kRevolutionSpread = 0.1;

    //  A 300 rpm drive's turn in the Apple's cycles, and how far from it a
    //  measured revolution may be.
    static constexpr double  s_kTurnCycles = 204100.0;
    static constexpr double  s_kTurnSpread = 0.04;

    //  A version 2 WOZ's header, its CRC's place in it, and the INFO chunk's
    //  synchronized flag's place in the file.
    static constexpr size_t  s_kWozHeaderBytes   = 12;
    static constexpr size_t  s_kWozCrcOffset     = 8;
    static constexpr size_t  s_kInfoSynchronized = 23;
    static constexpr size_t  s_kInfoProtected    = 22;

    //  A module's version in its header, and the META keys for what made
    //  a captured image (FormatBuild, FormatLinkVersions).
    static constexpr size_t      s_kModuleVersionAt = 3;
    static constexpr const char  s_kBuildKey[]      = "casso_build";
    static constexpr const char  s_kLinkKey[]       = "cassolink";

    //  The streams made from each position's reads, by HashReads, so the
    //  passes over a capture make each once (MakeStream). The analysis runs
    //  on another thread than the reads, so the map is locked; it is emptied
    //  when it has s_kMadeStreams.
    struct MadeStream
    {
        bool    made     = false;
        bool    unstable = false;
        Stream  stream;
    };

    static constexpr size_t  s_kMadeStreams = 64;

    static inline std::mutex                                s_madeLock;
    static inline std::unordered_map<uint64_t, MadeStream>  s_made;
};
