#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Components/IInspectorComponent.h"
#include "Ui/DiskInspector/EditBar.h"
#include "Ui/DiskInspector/EditController.h"
#include "Ui/DiskInspector/IDiskInspectorHost.h"

struct ComparisonSource;
class  DiskCopy;
class  EditBar;
class  IDiskInspectorHost;
class  IInspectorComponentHost;
class  InspectorSession;
class  SectorsView;





////////////////////////////////////////////////////////////////////////////////
//
//  EditingPart
//
//  Sector editing: the Edit button and the edit bar on the Sector data tab,
//  typing into the
//  selected sector, and applying, undoing, redoing and saving a copy of the
//  edits through the host (FR-096 to FR-116).
//
////////////////////////////////////////////////////////////////////////////////

class EditingPart : public IInspectorComponent
{
public:
    EditingPart (InspectorSession & session, IInspectorComponentHost & host, SectorsView & byteView);

    void          Create  () override;
    void          Update  () override;
    bool          OnKey   (const DxuiKeyEvent & ev) override;
    std::wstring  GetTip  (POINT pointPx, RECT & outAnchorPx) const override;

    void  Layout              (const RECT & area, const DxuiDpiScaler & scaler);
    int   GetHeightPx         (int widthPx, const DxuiDpiScaler & scaler) const;

    //  "Edit", or "Done" while editing, in the Sector data tab's first
    //  header line.
    void  LayoutEditButton    (const RECT & rectPx, const DxuiDpiScaler & scaler);
    void  SetShown            (bool isShown);
    void  OnDiskStarted       (const DiskChange & change) override;
    void  OnAnalysisChanged   () override;
    bool  TakeReply           (const InspectorReply & reply) override;
    void  ToggleEditing       ();
    void  FollowEdits         ();
    bool  ConfirmDiscardEdits (const std::wstring & action, std::function<void()> afterSave);

    //  "There are unsaved changes to 2 sectors in mist.dsk.", or empty with
    //  none.
    static std::wstring  GetUnsavedText (const InspectorSession & session);

    std::function<void()>  TakeDueAction ();
    void  ApplyEdits          ();
    void  Undo                ();
    void  Redo                ();
    void  UndoApplied         ();
    void  RedoApplied         ();
    void  SaveEditedCopy      ();

    const EditBarState & GetState () const { return m_state; }

    //  Why the disk cannot be changed now, or empty (FR-102).
    static std::wstring  GetApplyBlock (const InspectorSession & session);

    //  Why side B's sectors cannot be edited, or empty.
    static std::wstring  GetBEditBlock (const ComparisonSource & source, const DiskCopy * copy, const IDiskInspectorHost & host);

private:
    //  One save's tracks before and after, the guest write counts it left,
    //  those an undo of it left, and the unsaved changes it saved (FR-107).
    struct AppliedEditRecord
    {
        vector<std::shared_ptr<const TrackCopy>>  before;
        vector<std::shared_ptr<const TrackCopy>>  after;
        vector<RecordWriteCount>                  countsAfter;
        vector<RecordWriteCount>                  countsUndone;
        std::string                               savedTo;
        EditController                            edits;
    };

    bool                      HandleEditKey       (const DxuiKeyEvent & ev);
    void                      UpdateEditBar       ();
    void                      OnEjected           ();
    void                      PasteIntoEdit       ();
    bool                      IsHistoryCurrent    (const vector<RecordWriteCount> & counts) const;
    bool                      IsLiveEditConfirmed ();
    vector<RecordWriteCount>  GetCurrentCounts    (const vector<SectorWrite> & writes) const;
    void                      PostApply           (const InspectorRequest & request);
    void                      PauseApply          ();
    void                      CancelApply         ();
    void                      TakeApplyReply      (const InspectorReply & reply);
    void                      TakeSaveCopyReply   (const InspectorReply & reply);
    bool                      GetBSectorBytes     (PendingEdit::Sector & outBytes) const;
    bool                      GetASectorBytes     (PendingEdit::Sector & outBytes) const;
    void                      UseBBytes           ();
    void                      UseABytes           ();
    bool                      CanCopySector       (int toSide) const;
    bool                      GetEditTarget       (const TrackAnalysis *& outTrack, int & outSector, int & outSide) const;
    std::wstring              GetBEditBlock       () const;
    int                       BeginTarget         (std::wstring & outReason);
    void                      DropStaleBEdits     ();
    bool                      SaveBEdits          ();
    void                      SaveBEditedCopy     ();
    int                       GetSelectedEdit     () const;
    void                      ShowEdit            (const PendingEdit & edit, int offset);
    static bool               IsSameFile          (const std::filesystem::path & a, const std::filesystem::path & b);

    InspectorSession           & m_session;
    IInspectorComponentHost    & m_host;
    SectorsView                & m_sectorsView;
    EditBar                    * m_editBar             = nullptr;
    DxuiButton                 * m_editButton          = nullptr;
    EditBarState                 m_state;
    int64_t                      m_editSig             = 0;
    vector<AppliedEditRecord>    m_history;
    int                          m_historyAt           = 0;
    InspectorRequest             m_lastApply;
    uint64_t                     m_applyRequest        = 0;
    uint64_t                     m_saveCopyRequest     = 0;
    bool                         m_isApplyWaiting      = false;
    bool                         m_isApplyPaused       = false;
    bool                         m_isLiveEditConfirmed = false;
    std::function<void()>        m_afterSave;
    std::function<void()>        m_dueAction;
};
