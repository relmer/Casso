#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/RunDiskModel.h"
#include "CassoExplorer/Window/DiskChoiceView.h"
#include "CassoExplorer/Model/RunPageModel.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoExplorer/Window/ReadTestView.h"

class DriveAlignmentChart;
class DriveSpeedGauge;
class DriveStepperMap;
class DriveVerifyGrid;
class DriveSpeedChart;





////////////////////////////////////////////////////////////////////////////////
//
//  RunPage
//
//  The page of one saved run. Its header has the test and date as the title
//  and one line of the drive, the computer, and the result, with a link to
//  the drive. Under it is the disk the run is on, with a field for its label,
//  a check box that marks it as the reference disk, the diagnosis, and a
//  button for the format and verify that the diagnosis requests. Then there
//  is a read-only section for each test in the run, with
//  the controls of the live test page filled from the saved results: the
//  speed's average, gauge, and chart of readings with the lowest, highest,
//  and mean; the verify's grid of sectors with the sectors passed and the
//  failures; the capture's summary; the alignment test's charts of the reads,
//  with a line for each finding; the cross-check's outcome, speeds, and
//  findings; and the read test's picture of the disk, verdict, and files, with
//  the test it was compared with while that run is saved. A section has a dot in the health's
//  color. A run that is no longer saved has a note in place of the sections.
//
//  The link, the disk's controls, and each map and chart are Tab stops. Enter
//  in the label's field saves it. In a map or a chart, the
//  arrow keys, Home, and End move between its cells. Otherwise Up and Down
//  scroll the page a line, Page Up and Page Down a page, and Home and End to
//  its top and bottom.
//
////////////////////////////////////////////////////////////////////////////////

class RunPage : public DriveTestFormPane
{
public:
    RunPage (IDriveTestHost & host, DriveTestServices & services);

    static constexpr int    kDotGapDip         = 8;
    static constexpr int    kStepNameDip       = 240;
    static constexpr int    kLabelCaptionDip   = 48;
    static constexpr int    kLabelFieldDip     = 240;
    static constexpr int    kReferenceWidthDip = 240;
    static constexpr int    kMaxLabelLength    = 64;
    static constexpr float  kFieldFontDip      = 12.0f;

    //  The page of the run, built from the saved runs and made visible.
    //  Find the cause opens the disk's checklist for a run opened from a disk's
    //  row, and the drive's otherwise.
    void  Open (const std::string & driveId, const std::string & runId, bool isOfDisk = false);

    //  The button of the format and verify set from the drive's state, after
    //  a connection or a running test changed.
    void  UpdateState();

    const RunPageModel  & GetModel     () const { return m_model; }
    const RunDiskModel  & GetDiskModel () const { return m_disk; }

    //  The part of the run's first grid of sectors that is in view; empty for
    //  none.
    RECT  GetGridRect  () const;

    bool  HandleKey    (const DxuiKeyEvent & ev) override;
    bool  BeginRename  () override { return false; }
    void  ApplyPending () override;

    DxuiButton  * GetCauseButton () const { return m_diskView.cause; }

    DiskChoiceView  & GetDiskView () { return m_choice; }

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

    IDxuiControl  * TakeFocusTarget () override { return m_choice.TakeFocusTarget(); }

private:
    using AlignDots   = std::array<DxuiStatusDot *, AlignmentResult::kFindingCount>;
    using AlignLabels = std::array<DxuiLabel *, AlignmentResult::kFindingCount>;

    struct StepRow
    {
        DxuiStatusDot  * dot    = nullptr;
        DxuiLabel      * name   = nullptr;
        DxuiLabel      * state  = nullptr;
        DxuiLabel      * detail = nullptr;
    };

    struct SectionView
    {
        DxuiLabel        * heading     = nullptr;
        DxuiStatusDot    * dot         = nullptr;
        DxuiLabel        * healthText  = nullptr;
        DxuiLabel        * outcome     = nullptr;
        DxuiLabel        * rpm         = nullptr;
        DriveSpeedGauge  * gauge       = nullptr;
        DriveSpeedChart  * chart       = nullptr;
        DxuiLabel        * options     = nullptr;
        DriveVerifyGrid  * grid        = nullptr;
        DxuiLabel        * halfLabel   = nullptr;
        DriveVerifyGrid  * halfGrid    = nullptr;
        DriveStepperMap  * map         = nullptr;
        DxuiLabel        * summary     = nullptr;
        DxuiLabel        * failures    = nullptr;

        DriveAlignmentChart   * alignment = nullptr;
        ReadTestView          * readTest  = nullptr;
        AlignDots               lineDots  = {};
        AlignLabels             lineWords = {};
        AlignLabels             lineTexts = {};
        std::vector<StepRow>    steps;
    };

    struct DiskView
    {
        DxuiLabel      * heading   = nullptr;
        DxuiLabel      * caption   = nullptr;
        DxuiTextInput  * field     = nullptr;
        DxuiButton     * save      = nullptr;
        DxuiCheckbox   * reference = nullptr;
        DxuiLabel      * diagnosis = nullptr;
        DxuiLabel      * verdict   = nullptr;
        DxuiLabel      * request   = nullptr;
        DxuiButton     * rerun     = nullptr;
        DxuiButton     * cause     = nullptr;
    };

    void  CreateDisk       ();
    int   PlaceDisk        (int left, int right, int top);
    int   PlaceDiagnosis   (int left, int right, int top);
    void  SaveLabel        ();
    void  SetReference     (bool isReference);
    void  UpdateDisk       ();
    bool  CanRerun         () const;

    void  CreateSection      (const RunSection & section);
    void  CreateSpeed        (const RunSection & section, SectionView & view);
    void  CreateVerify       (const RunSection & section, SectionView & view);
    void  CreateStepper      (const RunSection & section, SectionView & view);
    void  CreateAlignment    (const RunSection & section, SectionView & view);
    void  CreateCrossCheck   (const RunSection & section, SectionView & view);
    void  CreateReadTest     (const RunSection & section, SectionView & view);
    void  CreateRecovery     (const RunSection & section, SectionView & view);
    void  CreateSteps        (const RunSection & section, SectionView & view);
    void  CreateView         (SectionView & view);
    void  CreateImageButtons (const RecoveryScanData & data);
    void  AddViewStops       ();
    int   PlaceSection       (const SectionView & view, int left, int right, int top);
    int   PlaceSteps         (const SectionView & view, int left, int right, int top);
    void  ScrollBy           (int deltaPx);
    void  GoToDrive          ();

    DriveTestServices              & m_services;
    RunPageModel                     m_model;
    RunDiskModel                     m_disk;
    DiskView                         m_diskView;
    std::string                      m_driveId;
    std::string                      m_runId;
    bool                             m_isOfDisk       = false;
    bool                             m_isCausePending = false;
    std::optional<CauseTopic>        m_cause;
    std::vector<SectionView>         m_sections;
    std::unique_ptr<ReadTestView>    m_readTest;
    DiskChoiceView                   m_choice;
    DxuiLabel                      * m_missing        = nullptr;
};
