#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DiskChoiceForm.h"
#include "CassoLink/Diagnostics/DiskMatch.h"

class  IDriveTestHost;
struct DriveTestServices;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView
//
//  The part of a saved run's page that picks the run's disk. It is one of three:
//  the disk with a button that changes it; the question whether the disk is one
//  whose data matches, with Yes, No, and the reasons; or the drop-down of disks.
//  No opens the drop-down, and a read test with no match starts with it open.
//  A page calls Create in its CreateControls, adds the controls of GetStops to its
//  walk, calls Place in its PlaceControls, and calls HandleKey before its
//  other keys. onChanged is called when the page must be built again, and onResized
//  when it must be laid out again.
//
////////////////////////////////////////////////////////////////////////////////

class DiskChoiceView
{
public:
    static constexpr int                kCaptionDip   = 44;
    static constexpr int                kRowDip       = 32;
    static constexpr int                kGapDip       = 8;
    static constexpr const wchar_t    * kNoNameText   = L"No name";
    static constexpr const wchar_t    * kChooseText   = L"Choose disk...";
    static constexpr const wchar_t    * kYesText      = L"Yes";
    static constexpr const wchar_t    * kNoText       = L"No";
    static constexpr const wchar_t    * kSaveText     = L"Save";
    static constexpr const wchar_t    * kCancelText   = L"Cancel";
    static constexpr const wchar_t    * kWhichText    = L"Which disk is this?";
    static constexpr const wchar_t    * kNoMatchText  = L"This disk doesn't match any disk you've tested.";
    static constexpr const wchar_t    * kTooFewText   = L"Too little of this disk could be read to compare it with your other disks.";

    struct Callbacks
    {
        std::function<int (const DxuiLabel & label, int widthPx)>  measure;
        std::function<int (const std::wstring & label)>            buttonWidth;
        std::function<void()>                                      onChanged;
        std::function<void()>                                      onResized;
    };

    DiskChoiceView (IDriveTestHost & host, Callbacks callbacks);

    //  For a run that isn't saved, no controls are created. A page that has
    //  the disk's label elsewhere has only the button, with isLabelShown false.
    void  Create  (DxuiScrollPanel & panel, DriveTestServices & services, const std::string & runId, bool isLabelShown = true);
    void  Clear   ();
    bool  IsShown () const { return m_buttons[0] != nullptr; }

    std::vector<IDxuiControl *>  GetStops () const;

    //  Returns the bottom of the view.
    int  Place (DxuiScrollPanel & panel, int left, int right, int top);

    //  Enter in the name's field saves the disk. Returns false for a control
    //  that isn't the view's.
    bool  HandleKey (IDxuiControl * focused, const DxuiKeyEvent & ev);

    //  The control that has the focus after No, Choose disk..., or Cancel
    //  built the page again, or null.
    IDxuiControl  * TakeFocusTarget ();

    const DiskMatch  & GetMatch  () const { return m_match; }
    DxuiLabel        * GetTitle  () const { return m_title; }
    DiskChoiceForm   & GetForm   ()       { return m_form; }

    //  The buttons in order: Yes and No, Save and Cancel, or Choose disk...
    DxuiButton       * GetButton (size_t index) const { return m_buttons[index]; }

    static std::wstring  GetQuestionText (const TestDisk & disk);
    static std::wstring  GetReasonText   (const DiskMatch & match);

private:
    void  CreateLine     (DxuiScrollPanel & panel, const TestDisk * disk, bool isLabelShown);
    void  CreateQuestion (DxuiScrollPanel & panel, const TestDisk & disk);
    void  CreateForm     (DxuiScrollPanel & panel, const DiagnosticRun & run, const TestDisk * disk, bool canCancel);
    void  AddButton      (DxuiScrollPanel & panel, size_t index, const wchar_t * label, bool isPrimary, std::function<void()> onClick);
    void  OpenForm       (bool isOpen);
    void  UpdateForm     ();
    void  Save           (const DiskChoice & choice);
    void  SaveForm       ();

    IDriveTestHost               & m_host;
    Callbacks                      m_callbacks;
    DriveTestServices            * m_services       = nullptr;   // non-owning
    std::string                    m_runId;
    DiskMatch                      m_match;
    bool                           m_hasEnough      = false;
    DiskChoiceForm                 m_form;
    bool                           m_isFormOpen     = false;
    bool                           m_hasNote        = false;
    bool                           m_isFocusPending = false;
    DxuiLabel                    * m_caption        = nullptr;
    DxuiLabel                    * m_title          = nullptr;
    DxuiLabel                    * m_reason         = nullptr;
    std::array<DxuiButton *, 2>    m_buttons        = {};
};
