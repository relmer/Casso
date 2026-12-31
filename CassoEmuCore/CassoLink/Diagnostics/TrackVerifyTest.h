#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskCheck.h"
#include "CassoLink/Diagnostics/IAppleDiagnostic.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyResult
//
//  One sector's result byte from the Apple. NotTested is the value stored
//  for a sector the Apple has not tested yet. A run saved before NoDataField
//  was added has BadDataChecksum for a sector with no data field.
//
//  NeighborDamage and NeighborMisread are a sector that read correctly, then
//  failed when it was read again after the next track was written. Damage is
//  one that failed every retry, and a misread is one that a retry read. Both
//  have the kind of the failed read in bits 4 to 6, so compare them through
//  TrackVerifyTest::GetKind. A run saved before the retries were added has
//  NeighborDamage for either, with no kind of read.
//
////////////////////////////////////////////////////////////////////////////////

enum class VerifyResult : Byte
{
    Pass               = 0,
    Missing            = 1,
    BadAddressChecksum = 2,
    BadDataChecksum    = 3,
    DataMismatch       = 4,
    NeighborDamage     = 5,
    NoDataField        = 6,
    NeighborMisread    = 7,
    NotTested          = 0xFF
};





////////////////////////////////////////////////////////////////////////////////
//
//  VerifySector
//
//  One sector of the grid: its track and physical sector, the result of the
//  latest pass, the failures counted across passes, capped at 255, and the
//  result of the latest pass that failed. failedResult is Pass for a sector
//  with no failure, and for one whose failed pass the saved run doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

struct VerifySector
{
    int           track        = 0;
    int           sector       = 0;
    VerifyResult  result       = VerifyResult::NotTested;
    int           failures     = 0;
    VerifyResult  failedResult = VerifyResult::Pass;
};





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTotals
//
//  sectorsPassed is the sectors that passed on the latest pass, and
//  sectorsFailed the ones that failed on any pass, so a sector that failed and
//  then passed is in both. The failed sectors are also counted by kind, except
//  one whose failed pass the saved run doesn't have. totalFailures is the
//  failures counted across all passes.
//
////////////////////////////////////////////////////////////////////////////////

struct VerifyTotals
{
    int  sectorsPassed      = 0;
    int  sectorsFailed      = 0;
    int  sectorsTested      = 0;
    int  sectorsNotTested   = 0;
    int  missing            = 0;
    int  badAddressChecksum = 0;
    int  badDataChecksum    = 0;
    int  dataMismatch       = 0;
    int  neighborDamage     = 0;
    int  neighborMisread    = 0;
    int  noDataField        = 0;
    int  totalFailures      = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyLeaveFormat
//
//  What a format and verify leaves on the disk after its patterns: the last
//  pattern, an empty ProDOS volume, or an empty DOS 3.3 data disk. The
//  values are the saved results' byte.
//
////////////////////////////////////////////////////////////////////////////////

enum class VerifyLeaveFormat : Byte
{
    None   = 0,
    ProDos = 1,
    Dos33  = 2,
};





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyFormatOutcome
//
//  How the pass that leaves the disk formatted ended: not run, every sector
//  verified, or a sector failed or the pass stopped. The values are the
//  saved results' byte.
//
////////////////////////////////////////////////////////////////////////////////

enum class VerifyFormatOutcome : Byte
{
    NotRun = 0,
    Ready  = 1,
    Failed = 2,
};





////////////////////////////////////////////////////////////////////////////////
//
//  FailureCause
//
//  The likely cause of a writing test's failures, which FailureDiagnosis
//  finds. None is a run with no failures. Undetermined is a pattern that
//  doesn't settle the cause, and the result requests a second scratch disk.
//  The values are the saved results' byte.
//
////////////////////////////////////////////////////////////////////////////////

enum class FailureCause : Byte
{
    None          = 0,
    BadSpot       = 1,
    Drive         = 2,
    OffCenterDisk = 3,
    Undetermined  = 4,
};





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyFindings
//
//  What the PC adds to a verify's results: the oxide shedding warning, the
//  format the disk was left in with its volume name or number and how its
//  pass ended, and the likely cause of the failures. A bad spot has the
//  number of places and the track and sector of the first.
//
////////////////////////////////////////////////////////////////////////////////

struct VerifyFindings
{
    bool                 isOxideShedding = false;
    FailureCause         cause           = FailureCause::None;
    int                  spotCount       = 0;
    int                  spotTrack       = 0;
    int                  spotSector      = 0;
    VerifyLeaveFormat    leaveFormat     = VerifyLeaveFormat::None;
    VerifyFormatOutcome  formatOutcome   = VerifyFormatOutcome::NotRun;
    std::string          volumeName;
    int                  volumeNumber    = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest
//
//  The format and verify test, test id 2. The Apple formats each track,
//  writes a pattern to its 16 sectors, reads them back, and sends
//  CMDDTTRACK: the track, 16 result bytes in physical sector order, and the
//  count of address fields of another track that its reads passed.
//  The results area has the 8-byte header, 35 tracks of 16 result bytes, and
//  35 tracks of 16 failure counts. Offset 5 of the header is the pattern,
//  with bit 7 set when the neighbor-track check is on. After the counts are
//  the second half's results, the half, the phase and its track. The PC's
//  findings (VerifyFindings) are at kOffsetFindings of a saved run's area.
//
//  The request is the drive, the first and last track, the pass, the
//  pattern byte, the flags, and the disk ID. The first pass formats; a pass
//  after it rewrites each data field in place, except the first pass of the
//  run's second half, which formats each track half a sector after its old
//  sector 0. A pass whose data is from the PC, with the empty volume that
//  "Leave the disk formatted as" specifies, is rewritten in place and
//  verified last.
//
//  The disk ID is in physical sector kDiskIdSector of track 0, the second
//  half of ProDOS block 1: the signature, then the ID, then zeros.
//
////////////////////////////////////////////////////////////////////////////////

class TrackVerifyTest : public IAppleDiagnostic
{
public:
    static constexpr Byte    kTestId            = 2;
    static constexpr Byte    kModuleId          = 6;
    static constexpr int     kTrackCount        = 35;
    static constexpr int     kSectorsPerTrack   = 16;
    static constexpr int     kSectorCount       = kTrackCount * kSectorsPerTrack;
    static constexpr size_t  kTrackPayloadSize  = 1 + kSectorsPerTrack + 1;
    static constexpr size_t  kResultsHeaderSize = 8;
    static constexpr size_t  kResultsAreaSize   = kResultsHeaderSize + 2 * kSectorCount;
    static constexpr Byte    kMaxStatus         = 6;
    static constexpr Byte    kMaxPattern        = 4;
    static constexpr Byte    kPatternMask       = 0x07;
    static constexpr Byte    kNeighborCheckBit  = 0x80;
    static constexpr Byte    kReadOnlyBit       = 0x40;
    static constexpr Byte    kMaxResult         = 7;
    static constexpr int     kMaxFailureCount   = 255;

    //  The patterns.
    static constexpr Byte    kPatternIdentity    = 0;
    static constexpr Byte    kPatternDense       = 1;
    static constexpr Byte    kPatternSparse      = 2;
    static constexpr Byte    kPatternAlternating = 4;

    //  The request's flags: each data field rewritten in place, each track
    //  formatted half a sector after its old sector 0, and the data from the
    //  PC.
    static constexpr Byte    kFlagInPlace       = 0x01;
    static constexpr Byte    kFlagMidpoint      = 0x02;
    static constexpr Byte    kFlagDataFromPc    = 0x04;

    static constexpr size_t  kRequestFlags      = 5;
    static constexpr size_t  kRequestDiskId     = 6;
    static constexpr size_t  kRequestSize       = kRequestDiskId + std::tuple_size_v<DiskId>;

    //  The disk ID sector.
    static constexpr int     kDiskIdTrack         = 0;
    static constexpr int     kDiskIdSector        = 6;
    static constexpr size_t  kDiskIdSignatureSize = 8;
    static constexpr char    kDiskIdSignature[kDiskIdSignatureSize + 1] = "CASSO ID";

    //  CMDDTPHASE's phases.
    static constexpr int     kPhaseWrite        = 0;
    static constexpr int     kPhaseRead         = 1;
    static constexpr int     kPhaseNeighbor     = 2;
    static constexpr int     kPhaseData         = 3;
    static constexpr size_t  kPhasePayloadSize  = 2;

    //  The second half's results and the half, after the counts.
    static constexpr size_t  kOffsetSecondHalf  = kResultsHeaderSize + 2 * kSectorCount;
    static constexpr size_t  kOffsetHalf        = kOffsetSecondHalf + kSectorCount;
    static constexpr size_t  kAppleAreaSize     = kOffsetHalf + 3;

    //  The PC's findings in a saved run: the oxide warning, the format left,
    //  its outcome, the DOS 3.3 volume number, the ProDOS volume name, and
    //  the cause of the failures with a bad spot's count, capped at 255,
    //  track, and sector. A run saved before the cause was added ends at
    //  kOffsetCause.
    static constexpr size_t  kOffsetFindings    = 0x700;
    static constexpr size_t  kVolumeNameMax     = 15;
    static constexpr size_t  kOffsetCause       = kOffsetFindings + 4 + kVolumeNameMax;
    static constexpr size_t  kSavedAreaSize     = kOffsetCause + 4;

    //  The oxide shedding rule: the failing sectors on tracks that passed
    //  in full on the first pass rise on each of the last kOxideRises passes
    //  and reach kOxideMinFailures.
    static constexpr int     kOxideRises        = 2;
    static constexpr int     kOxideMinFailures  = 3;

    //  The empty volumes' defaults.
    static constexpr const char *  kDefaultVolumeName   = "BLANK";
    static constexpr int           kDefaultVolumeNumber = 254;
    static constexpr int           kMinVolumeNumber     = 1;
    static constexpr int           kMaxVolumeNumber     = 254;

    Byte         GetTestId      () const override { return kTestId; }
    std::string  GetDisplayName () const override { return "Read/write test"; }
    Byte         GetModuleId    () const override { return kModuleId; }
    bool         WritesToDisk   () const override { return true; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override;

    static HRESULT  DecodeTrack   (std::span<const Byte> payload, int & outTrack, std::array<VerifyResult, kSectorsPerTrack> & outResults);
    //  The count of address fields of another track, up to 255, of a payload
    //  that DecodeTrack accepts.
    static int      GetOtherTrackFields (std::span<const Byte> payload) { return payload[kTrackPayloadSize - 1]; }

    static HRESULT  DecodeSectors (std::span<const Byte> results, std::vector<VerifySector> & outSectors);

    //  Each sector's latest result: the second half's for a sector it tested,
    //  and the first half's for the rest. DecodeSectors has the first half's.
    static HRESULT  DecodeLatest  (std::span<const Byte> results, std::vector<VerifySector> & outSectors);

    //  The saved failure counts are of both halves. Sets a sector's count to 0
    //  in a half that passed, when the results of the two halves account for
    //  every failure of that sector.
    static void     SplitFailures (std::vector<VerifySector> & firstHalf, std::vector<VerifySector> & secondHalf);

    static void     ComputeTotals (const std::vector<VerifySector> & sectors, VerifyTotals & outTotals);

    //  A results area as the Apple lays it out, from sectors the PC has: the
    //  header with the status, slot, drive, and pattern byte, then each
    //  sector's latest result, then each one's failure count. A sector the
    //  list lacks is not tested.
    static void     BuildResults  (const std::vector<VerifySector> & sectors, Byte status, Byte slot, Byte drive, Byte pattern, std::vector<Byte> & outResults);

    static bool     IsResultValid (Byte value);
    static bool     IsFailure     (VerifyResult result);

    //  Whether a sector failed on any pass.
    static bool     HasFailure    (const VerifySector & sector);

    //  A result without the kind of its failed read, and that kind, or Pass
    //  for a result without one.
    static VerifyResult  GetKind      (VerifyResult result);
    static VerifyResult  GetReadError (VerifyResult result);

    //  CMDDTVERIFY's request, kRequestSize bytes.
    static void     BuildRequest  (Byte drive, int firstTrack, int lastTrack, int pass, Byte pattern, Byte flags, const DiskId & diskId, std::vector<Byte> & outRequest);

    //  The flags of pass `pass` of `passes` pattern passes: none for the
    //  first, kFlagMidpoint for the first of the second half, and
    //  kFlagInPlace for the rest. The second half starts at
    //  GetMidpointPass, or never, as 0, for a run of one pass.
    static Byte     GetPassFlags    (int pass, int passes);
    static int      GetMidpointPass (int passes);

    //  The ID sector's 256 bytes for `diskId`, and the ID in a sector's
    //  bytes when they have the signature.
    static void     BuildDiskIdSector (const DiskId & diskId, std::span<Byte> outSector);
    static bool     TryReadDiskId     (std::span<const Byte> sector, DiskId & outDiskId);

    //  The second half's results of an area that has them, with the same
    //  failure counts as DecodeSectors. outHasSecondHalf is false, with no
    //  sectors, for an area that ends before them or whose half is not 2.
    static HRESULT  DecodeSecondHalf (std::span<const Byte> results, std::vector<VerifySector> & outSectors, bool & outHasSecondHalf);

    //  The area BuildResults builds, with the second half's results when
    //  hasSecondHalf is set, and the PC's findings.
    static void     BuildSavedResults (const std::vector<VerifySector> & sectors, const std::vector<VerifySector> & secondHalf, bool hasSecondHalf,
                                       const VerifyFindings & findings, Byte status, Byte slot, Byte drive, Byte pattern, std::vector<Byte> & outResults);
    static void     DecodeFindings    (std::span<const Byte> results, VerifyFindings & outFindings);

    //  The oxide shedding rule over each pattern pass's results, in pass
    //  order, kSectorCount results each, by track and then sector.
    static bool     IsOxideShedding (const std::vector<std::vector<VerifyResult>> & passes);

    //  A ProDOS volume name ProDOS accepts: 1 to 15 letters, digits, and
    //  periods, starting with a letter.
    static bool     IsVolumeNameValid (const std::string & name);

    //  The empty volume "Leave the disk formatted as" writes, in DOS 3.3
    //  order: a ProDOS volume with Casso's block 0, which prints a message
    //  and stops, or a DOS 3.3 data disk with an empty catalog and no DOS.
    //  Either has the ID sector for `diskId`. E_INVALIDARG for None, a name
    //  ProDOS doesn't accept, or a volume number outside 1 to 254.
    static HRESULT  BuildEmptyVolume (VerifyLeaveFormat format, const std::string & volumeName, int volumeNumber, const DiskId & diskId, std::vector<Byte> & outImage);

    //  A physical sector's bytes in a DOS 3.3-ordered image.
    static void     GetImageSector (const std::vector<Byte> & image, int track, int sector, std::array<Byte, DiskCheckReply::kSectorBytes> & outData);

private:
    static constexpr size_t  kOffsetTestId   = 0;
    static constexpr size_t  kOffsetStatus   = 1;
    static constexpr size_t  kOffsetSlot     = 2;
    static constexpr size_t  kOffsetDrive    = 3;
    static constexpr size_t  kOffsetPattern  = 5;
    static constexpr size_t  kSecondHalf     = 2;
    static constexpr Byte    kKindMask       = 0x0F;
    static constexpr int     kReadErrorShift = 4;
    static constexpr size_t  kOffsetResults  = kResultsHeaderSize;
    static constexpr size_t  kOffsetFailures = kResultsHeaderSize + kSectorCount;
};
