#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteKind
//
//  Full is the full suite, which tests a drive. Surface is the surface test,
//  which tests a disk: every pattern with several reads of each write, and the
//  speed before and after them. Quick is the quick suite, which tests a drive
//  in less time: the whole tracks of the stepper test, and one pass each of
//  Dense and Sparse without the neighbor-track check. ReadWrite is the
//  read/write test alone: the full suite's patterns with two passes of each,
//  and no speed or stepper step.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveSuiteKind : Byte
{
    Full,
    Surface,
    Quick,
    ReadWrite
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteStepKind
//
//  The kinds of step in the full suite. CheckAndFormat is the disk check and
//  the format of track 0; Verify is format and verify with one pattern, for
//  the passes setting's number of passes; Leave is the pass that leaves the
//  disk formatted as an empty volume. Alignment is the alignment test, on a
//  commercial disk that the user puts in the drive, or skips.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveSuiteStepKind : Byte
{
    CheckAndFormat,
    Speed,
    Stepper,
    Verify,
    Leave,
    Alignment
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteStepState
//
//  Where a step is. A step that was stopped by Cancel, or never started, is
//  Skipped.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveSuiteStepState : Byte
{
    Waiting,
    Running,
    Passed,
    Warning,
    Failed,
    Skipped
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteStepEnd
//
//  How a step ended, as the sequence treats it. Done is any step that ran to its
//  end, with any result. Canceled is a step the user stopped. DiskStopped is
//  a disk check that stopped the step: a blocked disk, a write-protected
//  disk, or a confirmation the user declined. DriveError is a drive
//  that isn't there, has no disk, or has an unformatted disk. Skipped is a
//  step the user chose not to run, after which the suite goes on.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveSuiteStepEnd : Byte
{
    Done,
    Canceled,
    DiskStopped,
    DriveError,
    Skipped
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteEnd
//
//  How the suite ended. Running is a suite that has not ended. SpeedRed is a
//  suite that stopped after the speed measurement, and LinkFailed is a suite
//  whose link to the Apple failed.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveSuiteEnd : Byte
{
    Running,
    Complete,
    Canceled,
    SpeedRed,
    DiskStopped,
    DriveError,
    LinkFailed
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteStep
//
//  One step of the plan. pattern is the pattern of a Verify step.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveSuiteStep
{
    DriveSuiteStepKind  kind    = DriveSuiteStepKind::CheckAndFormat;
    Byte                pattern = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteSettings
//
//  What the user sets before the suite starts: the passes of each pattern,
//  the neighbor-track check, and "Leave the disk formatted as". reads is the
//  reads of each write. firstTrack and lastTrack are the tracks the stepper test and format and verify cover,
//  all 35 for a suite that is run by a user; a test sets fewer to run the
//  suite in less time. hasAlignment is the alignment test as the last step of
//  a full suite.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveSuiteSettings
{
    static constexpr int  kMinPasses     = 1;
    static constexpr int  kMaxPasses     = 10;
    static constexpr int  kDefaultPasses = 2;

    DriveSuiteKind  kind            = DriveSuiteKind::Full;
    int             passes          = kDefaultPasses;
    int             reads           = 1;
    bool            isNeighborCheck = true;
    bool            hasAlignment    = false;
    VerifyFindings  leave;
    int             firstTrack      = 0;
    int             lastTrack       = TrackVerifyTest::kTrackCount - 1;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteStepResult
//
//  What a step reports to the sequence. state is the step's result when it
//  is Done: Passed, Warning, or Failed. meanRpm is the mean of a speed
//  step's readings, which hasSpeed indicates.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveSuiteStepResult
{
    DriveSuiteStepEnd    end      = DriveSuiteStepEnd::Done;
    DriveSuiteStepState  state    = DriveSuiteStepState::Passed;
    double               meanRpm  = 0.0;
    bool                 hasSpeed = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IDriveSuiteSteps
//
//  The work of each step, which the sequence calls in order. A failed
//  HRESULT is a link that failed, and ends the suite. ERROR_CANCELLED is
//  the user's Cancel.
//
////////////////////////////////////////////////////////////////////////////////

class IDriveSuiteSteps
{
public:
    virtual ~IDriveSuiteSteps() = default;

    virtual HRESULT  RunStep (size_t index, const DriveSuiteStep & step, DriveSuiteStepResult & outResult) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuite
//
//  The full suite's sequence. The steps, in order: the disk check and the
//  format of track 0, the speed measurement, the stepper test, format and
//  verify with each pattern, and the pass that leaves the disk formatted when
//  the settings have one. The disk check and its confirmation happen once,
//  in the first step. The surface test has no stepper test, and measures the
//  speed again last. The quick suite has only the Dense and Sparse patterns.
//  A full suite whose settings have the alignment test runs it last, after the
//  scratch disk's last write, since it needs a different disk.
//
//  The suite stops, and every step after it is Skipped, at a Cancel, at a
//  disk check that stops a step, at an Apple that returns no drive or no
//  disk, at a failed link, and after a speed measurement whose mean is in the
//  red band. A step whose results are bad, such as a failing stepper test or
//  failing sectors, does not stop the suite, and neither does a step the user
//  skips.
//
//  Run is called on the link's thread. GetSnapshot is called on any thread.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSuite
{
public:
    static constexpr int     kSpeedSeconds  = 10;
    static constexpr int     kSpeedMs       = kSpeedSeconds * 1000;
    static constexpr int     kPatternCount  = TrackVerifyTest::kPatternAlternating + 1;
    static constexpr double  kNominalRpm    = 300.0;

    //  The speed bands. Yellow is the acceptable range of Apple's Disk ][
    //  service procedure, 26 either side of center on its D-Speed scale.
    //  The target is as wide as the test's accuracy, 0.5 RPM either way.
    static constexpr double  kGreenLowRpm   = 298.5;
    static constexpr double  kGreenHighRpm  = 301.5;
    static constexpr double  kYellowLowRpm  = 297.3;
    static constexpr double  kYellowHighRpm = 302.8;
    static constexpr double  kTargetLowRpm  = 299.5;
    static constexpr double  kTargetHighRpm = 300.5;

    //  The usual lengths of the steps on a //c, for the time left. The passes
    //  are one pass with the neighbor-track check and one without it.
    static constexpr int64_t  kUsualCheckMs       = 5'000;
    static constexpr int64_t  kUsualStepperMs     = 546'000;
    static constexpr int64_t  kUsualWholeTracksMs = 68'000;
    static constexpr int64_t  kUsualPassMs        = 122'000;
    static constexpr int64_t  kUsualPlainPassMs   = 70'000;
    static constexpr int64_t  kUsualAlignmentMs   = 75'000;

    //  The test ids of the sections that are not a test's results.
    static constexpr Byte    kCheckTestId   = 4;
    static constexpr Byte    kResultTestId  = 9;

    using ChangedFn = std::function<void()>;
    using NowFn     = std::function<int64_t()>;

    //  When a step, or the suite, started and ended, in milliseconds of the
    //  suite's clock, and -1 for one that hasn't.
    struct Span
    {
        int64_t  startMs = -1;
        int64_t  endMs   = -1;

        //  The time so far, or the total of one that ended; 0 before the
        //  start.
        int64_t  GetElapsedMs (int64_t nowMs) const { return (startMs < 0) ? 0 : ((endMs < 0) ? nowMs : endMs) - startMs; }
    };

    struct Snapshot
    {
        std::vector<Span>                 spans;
        Span                              total;
        int64_t                           nowMs   = 0;
        std::vector<DriveSuiteStepState>  states;
        size_t                            current = 0;
        DriveSuiteEnd                     end     = DriveSuiteEnd::Running;
        HRESULT                           hr      = S_OK;
    };

    explicit DriveSuite (const DriveSuiteSettings & settings);

    const DriveSuiteSettings          & GetSettings () const { return m_settings; }
    const std::vector<DriveSuiteStep> & GetPlan     () const { return m_plan; }

    //  Called after each step starts or ends, on the thread of Run.
    void  SetOnChanged (ChangedFn fn) { m_onChanged = std::move (fn); }

    //  The clock in place of the system's, for a test.
    void  SetNow (NowFn fn) { m_now = std::move (fn); }

    //  Stops the suite's clock while the user has a question to answer, and
    //  starts it again from the same time.
    void  SetPaused (bool isPaused);

    //  Runs every step of the plan, or until one stops the suite. isCanceled
    //  is checked before each step. Returns the HRESULT of a failed link, and
    //  S_OK for any other end.
    HRESULT  Run (IDriveSuiteSteps & steps, const std::function<bool()> & isCanceled);

    Snapshot  GetSnapshot () const;

    static std::vector<DriveSuiteStep>  BuildPlan (const DriveSuiteSettings & settings);

    //  Passed within 3 RPM of 300, Warning within 6, and Failed beyond.
    static DriveSuiteStepState  ClassifySpeed (double meanRpm);

    //  True for any end but Complete and Running.
    static bool  HasStoppedEarly (DriveSuiteEnd end);

    //  The time the current step and the steps after it need. A step has its
    //  kind's usual length until one of its kind ends, and then that length.
    static int64_t  EstimateMsLeft (const std::vector<DriveSuiteStep> & plan, const DriveSuiteSettings & settings, const Snapshot & snapshot);

private:
    static int64_t            GetUsualMs  (DriveSuiteStepKind kind, const DriveSuiteSettings & settings);
    static std::vector<Byte>  GetPatterns (DriveSuiteKind kind);

    DriveSuiteEnd  Judge    (const DriveSuiteStep & step, HRESULT hr, const DriveSuiteStepResult & result, DriveSuiteStepState & outState) const;
    void           SetState (size_t index, DriveSuiteStepState state);
    void           SetEnd   (DriveSuiteEnd end, HRESULT hr);
    int64_t        GetNowMs () const;
    int64_t        GetClock () const { return m_now ? m_now() : (int64_t) GetTickCount64(); }

    DriveSuiteSettings           m_settings;
    std::vector<DriveSuiteStep>  m_plan;
    ChangedFn                    m_onChanged;
    NowFn                        m_now;

    mutable std::mutex                m_lock;
    std::vector<DriveSuiteStepState>  m_states;
    std::vector<Span>                 m_spans;
    Span                              m_total;
    int64_t                           m_pausedAtMs = -1;    // the suite's time when it was paused, or -1
    int64_t                           m_pausedMs   = 0;     // the total of the pauses that ended
    size_t                            m_current    = 0;
    DriveSuiteEnd                     m_end        = DriveSuiteEnd::Running;
    HRESULT                           m_hr         = S_OK;
};
