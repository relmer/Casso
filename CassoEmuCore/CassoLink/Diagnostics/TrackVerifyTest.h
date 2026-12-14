#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/IAppleDiagnostic.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyResult
//
//  One sector's result byte from the Apple. NotTested is the value stored
//  for a sector the Apple has not tested yet.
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
    NotTested          = 0xFF
};





////////////////////////////////////////////////////////////////////////////////
//
//  VerifySector
//
//  One sector of the grid: its track and physical sector, the result of the
//  latest pass, and the failures counted across passes, capped at 255.
//
////////////////////////////////////////////////////////////////////////////////

struct VerifySector
{
    int           track    = 0;
    int           sector   = 0;
    VerifyResult  result   = VerifyResult::NotTested;
    int           failures = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  VerifyTotals
//
//  The sectors of the latest results by kind, and the failures counted across
//  all passes. A sector that failed on an earlier pass and passes on the
//  latest is in sectorsPassed and is in totalFailures.
//
////////////////////////////////////////////////////////////////////////////////

struct VerifyTotals
{
    int  sectorsPassed      = 0;
    int  sectorsTested      = 0;
    int  sectorsNotTested   = 0;
    int  missing            = 0;
    int  badAddressChecksum = 0;
    int  badDataChecksum    = 0;
    int  dataMismatch       = 0;
    int  neighborDamage     = 0;
    int  totalFailures      = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TrackVerifyTest
//
//  The format and verify test, test id 2. The Apple formats each track,
//  writes a pattern to its 16 sectors, reads them back, and sends
//  CMDDTTRACK: the track, then 16 result bytes in physical sector order.
//  The results area has the 8-byte header, 35 tracks of 16 result bytes, and
//  35 tracks of 16 failure counts. Offset 5 of the header is the pattern,
//  with bit 7 set when the neighbor-track check is on.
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
    static constexpr size_t  kTrackPayloadSize  = 1 + kSectorsPerTrack;
    static constexpr size_t  kResultsHeaderSize = 8;
    static constexpr size_t  kResultsAreaSize   = kResultsHeaderSize + 2 * kSectorCount;
    static constexpr Byte    kMaxStatus         = 6;
    static constexpr Byte    kMaxPattern        = 3;
    static constexpr Byte    kNeighborCheckBit  = 0x80;
    static constexpr Byte    kMaxResult         = 5;
    static constexpr int     kMaxFailureCount   = 255;

    Byte         GetTestId      () const override { return kTestId; }
    std::string  GetDisplayName () const override { return "Format and verify"; }
    Byte         GetModuleId    () const override { return kModuleId; }
    bool         WritesToDisk   () const override { return true; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override;

    static HRESULT  DecodeTrack   (std::span<const Byte> payload, int & outTrack, std::array<VerifyResult, kSectorsPerTrack> & outResults);
    static HRESULT  DecodeSectors (std::span<const Byte> results, std::vector<VerifySector> & outSectors);
    static void     ComputeTotals (const std::vector<VerifySector> & sectors, VerifyTotals & outTotals);

    //  A results area as the Apple lays it out, from sectors the PC has: the
    //  header with the status, slot, drive, and pattern byte, then each
    //  sector's latest result, then each one's failure count. A sector the
    //  list lacks is not tested.
    static void     BuildResults  (const std::vector<VerifySector> & sectors, Byte status, Byte slot, Byte drive, Byte pattern, std::vector<Byte> & outResults);

    static bool     IsResultValid (Byte value);
    static bool     IsFailure     (VerifyResult result);

private:
    static constexpr size_t  kOffsetTestId   = 0;
    static constexpr size_t  kOffsetStatus   = 1;
    static constexpr size_t  kOffsetSlot     = 2;
    static constexpr size_t  kOffsetDrive    = 3;
    static constexpr size_t  kOffsetPattern  = 5;
    static constexpr size_t  kOffsetResults  = kResultsHeaderSize;
    static constexpr size_t  kOffsetFailures = kResultsHeaderSize + kSectorCount;
};
