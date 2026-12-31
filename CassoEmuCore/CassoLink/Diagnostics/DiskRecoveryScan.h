#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/DiskSectorReader.h"
#include "CassoLink/Diagnostics/IAppleDiagnostic.h"
#include "CassoLink/Diagnostics/SectorRecovery.h"
#include "CassoLink/Diagnostics/TrackAngles.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

class IDiskRecoveryLink;
class IFileSystem;
struct CassoLinkStatus;
enum class DiskFormat;





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryPhase
//
//  What a scan is doing. ReadingOnce is the pass that reads every sector
//  once, and Rereading the retries of the failed sectors. Confirming reads
//  the sectors a second time that only one read has returned, so they can be
//  classed as good. Capturing reads raw revolutions of the tracks with
//  sectors that failed again.
//
////////////////////////////////////////////////////////////////////////////////

enum class RecoveryPhase : Byte
{
    NotStarted,
    ReadingOnce,
    Rereading,
    Confirming,
    Capturing,
    Finished
};





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryProgress
//
//  Where a scan is: the phase, and the track just read. While capturing,
//  revolutions is the ones read from the track so far, and
//  revolutionLimit the most it is given.
//
////////////////////////////////////////////////////////////////////////////////

struct RecoveryProgress
{
    RecoveryPhase  phase           = RecoveryPhase::NotStarted;
    int            track           = 0;
    int            retry           = 0;
    int            revolutions     = 0;
    int            revolutionLimit = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryCounts
//
//  The sectors of a disk by class.
//
////////////////////////////////////////////////////////////////////////////////

struct RecoveryCounts
{
    int  notRead       = 0;
    int  readOnce      = 0;
    int  good          = 0;
    int  recovered     = 0;
    int  reconstructed = 0;
    int  unreadable    = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanOptions
//
//  revolutionsPerTrack is the limit for a track's captures at its three
//  positions together. With isConfirming clear, a sector whose first read
//  passes isn't read a second time, and its class stays ReadOnce.
//
////////////////////////////////////////////////////////////////////////////////

struct RecoveryScanOptions
{
    static constexpr int  kDefaultRetries     = 3;
    static constexpr int  kDefaultRevolutions = 50;

    Byte  drive               = 1;
    int   firstTrack          = 0;
    int   lastTrack           = NibbleFormat::kTrackCount - 1;
    int   retries             = kDefaultRetries;
    int   revolutionsPerTrack = kDefaultRevolutions;
    bool  isConfirming        = true;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRecoveryScan
//
//  The read-only scan, test id 7, which recovers what a failing disk has.
//  It never writes to the disk, so it has no disk check.
//
//  Run reads every sector once, then the failed sectors again (CMDDSREAD).
//  It reads the sectors that passed once a second time, and then captures
//  the tracks with a sector that is neither good nor recovered, at the track
//  and a quarter step to each side in turn, until every sector of the track
//  is good or recovered, or up to the limit. SectorRecovery classes each
//  sector.
//
//  Run is on the link's thread, and so are its callbacks: `onSector` for
//  each sector whose class changed, and `onProgress` after each read of a
//  track. RequestStop, the accessors and the image can be used from any
//  thread while it runs. A scan that is stopped ends with the status
//  Canceled, and what it recovered can be saved. An instance is for one
//  scan, so a stop requested before Run starts ends it at once.
//
//  The image has the 35 tracks of a .dsk or .po file, with zeros in each
//  sector that has no data, and those sectors are listed. With at least one
//  sector read, it can be built once the first pass is done, or from a scan
//  that ended before that.
//
//  The results area is the 8-byte header, then for each track its 16
//  results and 16 counts of retries (DiskScan.s), then in a saved run each
//  sector's class. The Apple's area has zeros in place of the classes.
//
////////////////////////////////////////////////////////////////////////////////

class DiskRecoveryScan : public IAppleDiagnostic
{
public:
    static constexpr Byte    kTestId               = 7;
    static constexpr Byte    kModuleId             = 8;
    static constexpr int     kTrackCount           = NibbleFormat::kTrackCount;
    static constexpr int     kSectorsPerTrack      = NibbleFormat::kSectorsPerTrack;
    static constexpr size_t  kSectorCount          = (size_t) kTrackCount * kSectorsPerTrack;

    //  A capture is 53 pages, or 52 with a language card, a little over two
    //  revolutions of a track.
    static constexpr int     kRevolutionsPerCapture = 2;

    //  A sector's results in CMDDSTRACK and the results area.
    static constexpr Byte    kResultRead           = DiskSectorReader::kResultRead;
    static constexpr Byte    kResultNotRead        = DiskSectorReader::kResultNotRead;

    static constexpr size_t  kResultsHeaderSize    = 8;
    static constexpr size_t  kRowSize              = 2 * kSectorsPerTrack;
    static constexpr size_t  kOffsetClasses        = kResultsHeaderSize + kTrackCount * kRowSize;
    static constexpr size_t  kResultsAreaSize      = kOffsetClasses + kSectorCount;

    //  The pitch, then the angle of each track from 1, after the classes. A
    //  run saved before they were added ends at kResultsAreaSize.
    static constexpr size_t  kOffsetAngles         = kResultsAreaSize;
    static constexpr size_t  kAnglesSize           = (size_t) kTrackCount * TrackAngle::kEncodedSize;

    //  The turns captured of each track, then the data of every sector by track
    //  and physical sector, with zeros for an unreadable one. A scan with
    //  no data ends before it, and so does a run saved before they were added.
    static constexpr size_t  kOffsetTurns          = kOffsetAngles + kAnglesSize;
    static constexpr size_t  kOffsetSectors        = kOffsetTurns + kTrackCount;
    static constexpr size_t  kSectorsSize          = kSectorCount * NibbleFormat::kSectorByteSize;
    static constexpr size_t  kSavedAreaSize        = kOffsetSectors + kSectorsSize;

    using SectorFn   = std::function<void (const RecoveredSector & sector)>;
    using ProgressFn = std::function<void (const RecoveryProgress & progress)>;
    using ClassList  = std::array<SectorClass, kSectorCount>;

    //  How many times each sector was read again, and how many turns of each
    //  track were captured.
    struct Effort
    {
        std::array<Byte, kSectorCount>  retries = {};
        std::array<Byte, kTrackCount>   turns   = {};
    };

    DiskRecoveryScan();

    Byte         GetTestId      () const override { return kTestId; }
    std::string  GetDisplayName () const override { return "Read-only scan"; }
    Byte         GetModuleId    () const override { return kModuleId; }
    bool         WritesToDisk   () const override { return false; }

    HRESULT      Decode         (std::span<const Byte> results, DiagnosticReport & outReport) const override;

    HRESULT  Run         (IDiskRecoveryLink & link, const RecoveryScanOptions & options, const SectorFn & onSector = SectorFn(), const ProgressFn & onProgress = ProgressFn());
    void     RequestStop () { m_isStopRequested = true; }

    DiagnosticStatus              GetStatus  () const;
    RecoveredSector               GetSector  (int track, int sector) const;
    std::vector<RecoveredSector>  GetSectors () const;
    RecoveryCounts                GetCounts  () const;
    ClassList                     GetClasses () const;
    Effort                        GetEffort  () const;
    void                          GetAngles  (SectorPitch & outPitch, TrackAngles::AngleList & outAngles) const;
    bool                          CanSave    () const;

    //  E_INVALIDARG for a format other than Dsk, Do and Po, and
    //  ERROR_NOT_READY before CanSave is true. outMissing has the sectors
    //  with zeros in the image, by track and then physical sector.
    HRESULT  BuildImage   (DiskFormat format, std::vector<Byte> & outImage, std::vector<RecoveredSector> & outMissing) const;
    HRESULT  SaveImage    (IFileSystem & fileSystem, const std::wstring & path, DiskFormat format, std::vector<RecoveredSector> & outMissing) const;

    void     BuildResults (Byte slot, Byte drive, std::vector<Byte> & outResults) const;

    static void  AddCount (SectorClass sectorClass, RecoveryCounts & ioCounts);

    //  The classes of a saved run, all NotRead for the Apple's results area.
    static HRESULT      DecodeClasses  (std::span<const Byte> results, ClassList & outClasses);

    //  Where the sectors are around the disk, untimed for a saved run
    //  without them.
    static void         DecodeAngles   (std::span<const Byte> results, SectorPitch & outPitch, TrackAngles::AngleList & outAngles);

    static void         DecodeEffort   (std::span<const Byte> results, Effort & outEffort);

    //  The data of every sector by track and physical sector, or empty for a
    //  run with no data.
    static void         DecodeSectors  (std::span<const Byte> results, std::vector<Byte> & outSectors);

    //  The image of that data, with E_INVALIDARG for a format other than Dsk,
    //  Do and Po.
    static HRESULT      ToImage        (std::span<const Byte> sectors, DiskFormat format, std::vector<Byte> & outImage);

    static std::string  GetSummaryText (const RecoveryCounts & counts);

    //  What a result of a drive that isn't verified includes.
    static std::string  GetUnverifiedDriveText ();

private:
    static constexpr size_t  kOffsetTestId      = 0;
    static constexpr size_t  kOffsetStatus      = 1;
    static constexpr size_t  kOffsetSlot        = 2;
    static constexpr size_t  kOffsetDrive       = 3;
    static constexpr size_t  kOffsetDone        = 6;
    static constexpr int     kPositionsPerTrack = 4;
    static constexpr int     kLastPosition      = kTrackCount * kPositionsPerTrack - 1;

    //  The positions a track is captured at, in turn, from its center.
    static constexpr std::array<int, 3>  kCaptureOffsets = { 0, -1, 1 };

    //  One Run's link, options and callbacks, and the state of its reads.
    struct Context
    {
        IDiskRecoveryLink          & link;
        const RecoveryScanOptions  & options;
        const SectorFn             & onSector;
        const ProgressFn           & onProgress;
        RecoveryPhase                phase          = RecoveryPhase::ReadingOnce;
        bool                         isCanceled     = false;
    };

    static size_t   GetIndex      (int track, int sector) { return (size_t) track * kSectorsPerTrack + (size_t) sector; }
    static bool     IsSettled     (SectorClass sectorClass, bool isConfirming);
    static void     ReadRetries   (std::span<const Byte> rows, Effort & outEffort);
    static HRESULT  CheckOptions  (const RecoveryScanOptions & options);

    HRESULT  RunPhases        (Context & context);
    HRESULT  ReadSectors      (Context & context, int firstTrack, int lastTrack, int retries);
    void     AddTrack         (Context & context, const DiskSectorReader::TrackRead & read);
    HRESULT  ConfirmSectors   (Context & context);
    HRESULT  CaptureTracks    (Context & context);
    HRESULT  CaptureTrack     (Context & context, int track);
    void     AddCapture       (int track, int capture, std::span<const Byte> bytes);
    void     AddTurns         (int track);
    void     ClassifyTrack    (Context & context, int track);
    void     SetSector        (Context & context, const RecoveredSector & sector);
    bool     IsTrackSettled   (const Context & context, int track) const;
    bool     HasClass         (int track, SectorClass sectorClass) const;
    void     SetStatus        (DiagnosticStatus status);
    void     ClearUnread      ();
    void     ReportProgress   (const Context & context, int track, int retry, int revolutions) const;

    //  Used on Run's thread alone.
    std::vector<SectorRecovery>   m_evidence;

    //  Guarded by m_lock.
    mutable std::mutex            m_lock;
    std::vector<RecoveredSector>  m_sectors;
    std::vector<Byte>             m_rows;
    std::array<Byte, kTrackCount> m_turns           = {};
    SectorPitch                   m_pitch;
    TrackAngles::AngleList        m_angles          = {};
    DiagnosticStatus              m_status          = DiagnosticStatus::Running;
    bool                          m_isFirstPassDone = false;

    std::atomic<bool>             m_isStopRequested { false };
};
