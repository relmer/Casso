#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceVerdict
//
//  The result of a surface test. BadSpots is errors that repeat on a few tracks,
//  and FailsAcross is errors that repeat on many. Unclear is errors that never
//  repeat, which can be the disk's or the drive's. DriveFault is a drive whose
//  speed changed, or that read another track. The values are the saved results'
//  byte.
//
////////////////////////////////////////////////////////////////////////////////

enum class SurfaceVerdict : Byte
{
    NotFinished = 0,
    Good        = 1,
    BadSpots    = 2,
    FailsAcross = 3,
    DriveFault  = 4,
    Unclear     = 5,
};





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceInput
//
//  What a surface test measured: each pattern's passes, kSectorCount results a
//  pass, the drive's speed at the start and the end and in its last good result
//  before the test, 0 for none, and a bit for each track where an address field
//  of another track was read.
//
////////////////////////////////////////////////////////////////////////////////

struct SurfaceInput
{
    using PassResults = std::vector<VerifyResult>;

    std::vector<std::vector<PassResults>>  patterns;
    int                                    passes           = 1;
    double                                 lastGoodRpm      = 0.0;
    double                                 startRpm         = 0.0;
    double                                 endRpm           = 0.0;
    uint64_t                               otherTracks      = 0;
    bool                                   isFinished       = false;
    bool                                   isSpeedOutside   = false;
    bool                                   isDriveVerified  = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceData
//
//  A surface test's result. `spots` has a bit for each failing sector of each
//  track with errors that repeat. onceTracks is the count of tracks whose errors
//  didn't repeat, and otherTracks the count of tracks where an address field of
//  another track was read.
//
////////////////////////////////////////////////////////////////////////////////

struct SurfaceData
{
    static constexpr int  kTrackCount = TrackVerifyTest::kTrackCount;

    SurfaceVerdict                 verdict         = SurfaceVerdict::NotFinished;
    bool                           isDriveVerified = false;
    bool                           isSpeedFault    = false;
    bool                           isSpeedOutside  = false;
    double                         lastGoodRpm     = 0.0;
    double                         startRpm        = 0.0;
    double                         endRpm          = 0.0;
    int                            otherTracks     = 0;
    int                            onceTracks      = 0;
    std::array<Word, kTrackCount>  spots           = {};

    int  GetSpotTracks  () const;
    int  GetSpotSectors () const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SurfaceTest
//
//  The surface test's verdict, its saved results, and its text. The test writes
//  every pattern over several passes, reads each write several times, and moves
//  the sectors by half a sector partway through.
//
//  Each pattern's format starts at another angle, so a damaged spot can be in a
//  different sector for each one. Errors are therefore compared by track: a track
//  repeats when it fails in at least two of the layouts, which are the halves of
//  each pattern. The sectors listed are those of the last layout that failed,
//  which is the closest to the layout that is left on the disk.
//
////////////////////////////////////////////////////////////////////////////////

class SurfaceTest
{
public:
    static constexpr Byte    kTestId          = 12;
    static constexpr int     kReads           = 3;
    static constexpr int     kRepeatLayouts   = 2;
    static constexpr int     kAcrossTracks    = 12;
    static constexpr double  kMaxSpeedChange  = 0.01;

    struct Row
    {
        std::wstring  name;
        std::wstring  value;
    };

    static SurfaceData  Evaluate (const SurfaceInput & input);

    static void     Encode (const SurfaceData & data, std::vector<Byte> & outResults);
    static HRESULT  Decode (std::span<const Byte> results, SurfaceData & outData);

    //  The surface test's report of a saved run, or null for another run.
    static const DiagnosticReport * FindReport (const DiagnosticRun & run);

    //  Whether a saved run is a surface test that found the disk at fault in
    //  a verified drive, and one that found the drive at fault.
    static bool  IsDiskFault  (const DiagnosticRun & run);
    static bool  IsDriveFault (const DiagnosticRun & run);

    static std::wstring      GetHeading    (const SurfaceData & data);
    static std::wstring      GetDetail     (const SurfaceData & data);
    static std::vector<Row>  GetRows       (const SurfaceData & data);

    //  What to do next. `referenceDisk` is the label of the reference disk, or
    //  empty for none.
    static std::wstring      GetNextText   (const SurfaceData & data, const std::wstring & referenceDisk);

    //  The warning before a test in a drive that isn't verified.
    static constexpr const wchar_t  * kNotVerifiedText = L"This drive isn't verified, so the result can't separate the disk's errors from the drive's.";

private:
    static constexpr Byte    kVersion          = 1;
    static constexpr Byte    kFlagVerified     = 0x01;
    static constexpr Byte    kFlagSpeedFault   = 0x02;
    static constexpr Byte    kFlagSpeedOutside = 0x04;
    static constexpr size_t  kOffsetVersion    = 0;
    static constexpr size_t  kOffsetVerdict    = 1;
    static constexpr size_t  kOffsetFlags      = 2;
    static constexpr size_t  kHeaderSize       = 4;
    static constexpr size_t  kWordCount        = 5 + SurfaceData::kTrackCount;
    static constexpr double  kRpmScale         = 100.0;

    static bool          TryDecode     (const DiagnosticRun & run, SurfaceData & outData);
    static bool          IsSpeedChange (double from, double to);
    static void          AddTracks     (const SurfaceInput & input, SurfaceData & ioData);
    static Word          GetFailing    (const std::vector<SurfaceInput::PassResults> & passes, size_t first, size_t end, int track);
    static std::wstring  GetSpeedText  (const SurfaceData & data);
};
