#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskMatch.h"

class  IDriveTestHost;
struct DriveTestServices;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView
//
//  The Disk line of a saved run's results: the disk the run is on, or "No name",
//  and a button that picks the disk. When the run has no disk and its data
//  matches an earlier read, the line also has the matching disk, with a button
//  that accepts it.
//
//  A page calls Create in its CreateControls, adds the controls of GetStops to its
//  walk, and calls Place in its PlaceControls. `onChanged` is called after the
//  run's disk changes.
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
    static constexpr const wchar_t    * kAcceptText   = L"Yes, add it";
    static constexpr const wchar_t    * kAnotherText  = L"Choose another...";

    using MeasureFn = std::function<int (const DxuiLabel & label, int widthPx)>;
    using WidthFn   = std::function<int (const std::wstring & label)>;
    using ChangeFn  = std::function<void()>;

    DiskChoiceView (IDriveTestHost & host, MeasureFn measure, WidthFn buttonWidth, ChangeFn onChanged);

    //  For a run that isn't saved, no controls are created.
    void  Create  (DxuiScrollPanel & panel, DriveTestServices & services, const std::string & runId);
    void  Clear   ();
    bool  IsShown () const { return m_caption != nullptr; }

    std::vector<IDxuiControl *>  GetStops () const;

    //  Returns the bottom of the view.
    int  Place (DxuiScrollPanel & panel, int left, int right, int top);

    const DiskMatch  & GetMatch () const { return m_match; }
    DxuiLabel        * GetDisk  () const { return m_disk; }

    static std::wstring  GetMatchText (const TestDisk & disk, const DiskMatch & match);

private:
    void  Choose ();
    void  Accept ();

    IDriveTestHost     & m_host;
    MeasureFn            m_measure;
    WidthFn              m_buttonWidth;
    ChangeFn             m_onChanged;
    DriveTestServices  * m_services   = nullptr;   // non-owning
    std::string          m_runId;
    DiskMatch            m_match;
    DxuiLabel          * m_caption    = nullptr;
    DxuiLabel          * m_disk       = nullptr;
    DxuiLabel          * m_suggestion = nullptr;
    DxuiButton         * m_accept     = nullptr;
    DxuiButton         * m_choose     = nullptr;
};
