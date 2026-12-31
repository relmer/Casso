#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/DriveSuite.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckSide, CrossCheckStepKind, CrossCheckStep
//
//  The two drives of a cross-check are A, which formats the first disk, and
//  B. A step acts on its side's drive: a format of a disk, the speed
//  measurement, the move of the disk to the drive, or the alignment reads of
//  the disk in the drive.
//
////////////////////////////////////////////////////////////////////////////////

enum class CrossCheckSide : Byte
{
    A,
    B
};



enum class CrossCheckStepKind : Byte
{
    Format,
    Speed,
    Move,
    Read
};



struct CrossCheckStep
{
    CrossCheckStepKind  kind = CrossCheckStepKind::Format;
    CrossCheckSide      side = CrossCheckSide::A;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckOutcome
//
//  How a cross-check turned out. Agree is two drives that read each other's
//  disks cleanly and centered, at a speed in range. SpeedOutOfRange is clean
//  reads and a speed outside the green band. Each of the others is a
//  disagreement that keeps both drives unverified: the disk A wrote reads
//  off center on B, the disk B wrote reads off center on A, both do, or a
//  drive couldn't read the other's disk. Incomplete is a cross-check that
//  ended before it had every read and speed.
//
////////////////////////////////////////////////////////////////////////////////

enum class CrossCheckOutcome : Byte
{
    Incomplete,
    Agree,
    SpeedOutOfRange,
    OffCenterOnB,
    OffCenterOnA,
    OffCenterBoth,
    Unreadable
};





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckStepResult
//
//  What a step reports to the sequence. state is the step's result when end
//  is Done. A Read step that is Done has the reads of the disk in alignment.
//  meanRpm is a Speed step's mean, which hasSpeed indicates.
//
////////////////////////////////////////////////////////////////////////////////

struct CrossCheckStepResult
{
    DriveSuiteStepEnd    end          = DriveSuiteStepEnd::Done;
    DriveSuiteStepState  state        = DriveSuiteStepState::Passed;
    double               meanRpm      = 0.0;
    bool                 hasSpeed     = false;
    bool                 hasAlignment = false;
    AlignmentRun         alignment;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICrossCheckSteps
//
//  The work of each step, which the sequence calls in order. A failed
//  HRESULT is a link that failed, and ends the cross-check. ERROR_CANCELLED
//  is the user's Cancel.
//
////////////////////////////////////////////////////////////////////////////////

class ICrossCheckSteps
{
public:
    virtual ~ICrossCheckSteps() = default;

    virtual HRESULT  RunStep (size_t index, const CrossCheckStep & step, CrossCheckStepResult & outResult) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckData
//
//  What a cross-check measured: the drives' labels, each drive's speed, and
//  the alignment reads of the disk each wrote on the other drive. readOnB is
//  B's reads of the disk A wrote.
//
////////////////////////////////////////////////////////////////////////////////

struct CrossCheckData
{
    std::string   labelA;
    std::string   labelB;
    double        rpmA        = 0.0;
    double        rpmB        = 0.0;
    bool          hasSpeedA   = false;
    bool          hasSpeedB   = false;
    bool          hasReadOnB  = false;
    bool          hasReadOnA  = false;
    AlignmentRun  readOnB;
    AlignmentRun  readOnA;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheckResult
//
//  The findings of a cross-check: the outcome, the three alignment findings
//  of each read, each speed's band, and the level of the whole. A cross-check
//  is green only when the outcome is Agree. Every disagreement is yellow,
//  since the data doesn't indicate which drive is off, and a speed in the red band
//  is red.
//
////////////////////////////////////////////////////////////////////////////////

struct CrossCheckResult
{
    CrossCheckOutcome    outcome = CrossCheckOutcome::Incomplete;
    AlignmentResult      onB;
    AlignmentResult      onA;
    DriveSuiteStepState  speedA  = DriveSuiteStepState::Waiting;
    DriveSuiteStepState  speedB  = DriveSuiteStepState::Waiting;
    AlignLevel           level   = AlignLevel::Yellow;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CrossCheck
//
//  The cross-check of two drives, for a user who has no commercial disk. The
//  steps, in order: A formats a scratch disk, A's speed is measured, the
//  user moves the disk to B, B reads it with the alignment test's reads, B's
//  speed is measured, B formats the disk, the user moves it to A, and A
//  reads it. The formats go through the disk check, so each is confirmed
//  before it writes. A step that stops the cross-check, and every step
//  after it, ends the cross-check as Canceled, DiskStopped, DriveError, or
//  LinkFailed, with the later steps Skipped.
//
//  The results area saved for each drive is the 8-byte header, with the
//  side the drive was, the outcome, and a flags byte at kOffsetSide,
//  kOffsetOutcome, and kOffsetFlags. The two speeds follow in tenths of an
//  RPM as 32-bit words, then each label as a length byte and its bytes, then
//  the results area of the alignment test for each read that the flags
//  indicate, B's and then A's.
//
//  Run is called on the link's thread. GetSnapshot and GetData are called on
//  any thread.
//
////////////////////////////////////////////////////////////////////////////////

class CrossCheck
{
public:
    static constexpr Byte    kTestId            = 10;
    static constexpr size_t  kStepCount         = 8;
    static constexpr size_t  kMaxLabelBytes     = 64;
    static constexpr size_t  kResultsHeaderSize = 8;
    static constexpr size_t  kOffsetSide        = 4;
    static constexpr size_t  kOffsetOutcome     = 5;
    static constexpr size_t  kOffsetFlags       = 6;
    static constexpr size_t  kOffsetSpeedA      = 8;
    static constexpr size_t  kOffsetSpeedB      = 12;
    static constexpr size_t  kOffsetLabels      = 16;
    static constexpr Byte    kFlagSpeedA        = 0x01;
    static constexpr Byte    kFlagSpeedB        = 0x02;
    static constexpr Byte    kFlagReadOnB       = 0x04;
    static constexpr Byte    kFlagReadOnA       = 0x08;
    static constexpr double  kTenthsPerRpm      = 10.0;

    using ChangedFn = std::function<void()>;

    struct Snapshot
    {
        std::vector<DriveSuiteStepState>  states;
        size_t                            current = 0;
        DriveSuiteEnd                     end     = DriveSuiteEnd::Running;
        HRESULT                           hr      = S_OK;
    };

    CrossCheck (const std::string & labelA, const std::string & labelB);

    const std::vector<CrossCheckStep> & GetPlan () const { return m_plan; }

    //  Called after each step starts or ends, on the thread of Run.
    void  SetOnChanged (ChangedFn fn) { m_onChanged = std::move (fn); }

    //  Runs every step of the plan, or until one stops the cross-check.
    //  isCanceled is checked before each step. Returns the HRESULT of a
    //  failed link, and S_OK for any other end.
    HRESULT  Run (ICrossCheckSteps & steps, const std::function<bool()> & isCanceled);

    Snapshot        GetSnapshot () const;
    CrossCheckData  GetData     () const;

    static std::vector<CrossCheckStep>  BuildPlan ();

    //  The findings of the data, which is Incomplete until each read and
    //  each speed is there.
    static void  Evaluate (const CrossCheckData & data, CrossCheckResult & outResult);

    static bool  IsPassed (const CrossCheckResult & result) { return result.outcome == CrossCheckOutcome::Agree; }

    //  The text of each part, with the labels of the drives.
    static std::wstring  GetStepName    (const CrossCheckStep & step, const std::wstring & labelA, const std::wstring & labelB);
    static std::wstring  GetMoveText    (const CrossCheckStep & step, const std::wstring & labelA, const std::wstring & labelB);
    static std::wstring  GetOutcomeText (const CrossCheckResult & result, const std::wstring & labelA, const std::wstring & labelB);
    static std::wstring  GetEndText     (DriveSuiteEnd end);
    static std::wstring  GetReadText    (const AlignmentResult & result);

    //  The results area of a run saved for the drive that was `side`, and
    //  the data and side it has. ERROR_INVALID_DATA for an area that is
    //  too short, has another test's id, or has a read that doesn't decode.
    static void     BuildResults  (const CrossCheckData & data, CrossCheckSide side, Byte status, Byte slot, Byte drive, std::vector<Byte> & outResults);
    static HRESULT  DecodeResults (std::span<const Byte> results, CrossCheckData & outData, CrossCheckSide & outSide);

private:
    DriveSuiteEnd  Judge    (const CrossCheckStep & step, HRESULT hr, const CrossCheckStepResult & result, DriveSuiteStepState & outState) const;
    void           Store    (const CrossCheckStep & step, const CrossCheckStepResult & result);
    void           SetState (size_t index, DriveSuiteStepState state);
    void           SetEnd   (DriveSuiteEnd end, HRESULT hr);

    static bool  IsOffCenter (const AlignmentResult & result);

    std::vector<CrossCheckStep>  m_plan;
    ChangedFn                    m_onChanged;

    mutable std::mutex                m_lock;
    std::vector<DriveSuiteStepState>  m_states;
    CrossCheckData                    m_data;
    size_t                            m_current = 0;
    DriveSuiteEnd                     m_end     = DriveSuiteEnd::Running;
    HRESULT                           m_hr      = S_OK;
};
