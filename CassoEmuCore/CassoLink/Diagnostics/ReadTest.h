#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskSectorReader.h"
#include "CassoLink/Diagnostics/IAppleDiagnostic.h"
#include "CassoLink/Diagnostics/ReadTestData.h"

class IDiskRecoveryLink;
enum class DiskFormat;





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestPhase
//
//  FirstRead reads every sector once, Retrying the failed ones again, and
//  SecondRead every sector a second time.
//
////////////////////////////////////////////////////////////////////////////////

enum class ReadTestPhase : Byte
{
    NotStarted,
    FirstRead,
    Retrying,
    SecondRead,
    Finished
};





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestProgress
//
//  The track last read, or being read while its sectors arrive, and the reads
//  of tracks done so far, out of the two each track has. Retries aren't counted.
//
////////////////////////////////////////////////////////////////////////////////

struct ReadTestProgress
{
    ReadTestPhase  phase      = ReadTestPhase::NotStarted;
    int            track      = 0;
    int            retry      = 0;
    int            tracksRead = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTest
//
//  The read test: every sector of a disk read twice, and each one that fails
//  read again. It never writes to the disk, so it has no disk check, and it
//  doesn't capture raw tracks.
//
//  Run is on the link's thread, and so is `onChange`, called after each sector
//  or track that arrives. RequestStop and the accessors can be used from any
//  thread while it runs. An instance is for one test.
//
//  A test that is stopped ends with the status Canceled, and has the sectors
//  read by then. The files are found when the test ends.
//
////////////////////////////////////////////////////////////////////////////////

class ReadTest : public IAppleDiagnostic
{
public:
    static constexpr Byte  kTestId   = ReadTestData::kTestId;
    static constexpr Byte  kModuleId = 8;
    static constexpr int   kRetries  = 3;
    static constexpr int   kReads    = 2;

    using ChangeFn = std::function<void()>;

    //  The range of tracks is for the tests.
    struct Options
    {
        Byte  drive      = 1;
        Byte  slot       = 0;
        int   firstTrack = 0;
        int   lastTrack  = NibbleFormat::kTrackCount - 1;
    };

    ReadTest();

    Byte         GetTestId      () const override { return kTestId; }
    std::string  GetDisplayName () const override { return "Read test"; }
    Byte         GetModuleId    () const override { return kModuleId; }
    bool         WritesToDisk   () const override { return false; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override;

    HRESULT  Run         (IDiskRecoveryLink & link, const Options & options, const ChangeFn & onChange = ChangeFn());
    void     RequestStop () { m_isStopRequested = true; }

    ReadTestData      GetData     () const;
    ReadTestProgress  GetProgress () const;

    //  An image can be built from a test that ended with at least one sector
    //  read. outMissing has the sectors with zeros in it, by index.
    //  E_INVALIDARG for a format other than Dsk, Do and Po, and
    //  ERROR_NOT_READY before CanSave is true.
    bool     CanSave    () const;
    HRESULT  BuildImage (DiskFormat format, std::vector<Byte> & outImage, std::vector<size_t> & outMissing) const;

    static std::string  GetSummaryText (const ReadCounts & counts);

private:
    using SectorData = SectorRecovery::SectorData;

    void  AddPage   (const DiskSectorReader::Page & page);
    void  AddTrack  (const DiskSectorReader::TrackRead & read, ReadTestPhase phase);
    void  SetStatus (DiagnosticStatus status);
    void  Classify  (size_t at);
    void  Finish    ();

    //  Guarded by m_lock.
    mutable std::mutex       m_lock;
    ReadTestData             m_data;
    ReadTestProgress         m_progress;
    std::vector<SectorData>  m_sectors;
    std::vector<Byte>        m_hasData;
    std::vector<Byte>        m_passes;
    ReadTestData::SectorSet  m_hasMarks;                     // the sectors with a standard data field or a bad address field in any read

    std::atomic<bool>        m_isStopRequested { false };
};

