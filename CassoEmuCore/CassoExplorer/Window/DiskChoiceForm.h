#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DiskAssignment.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm
//
//  The controls that pick a disk: a drop-down with a new disk and every disk in
//  the catalog, a field for a new disk's name, and the side. The page of a run
//  and the dialog of the tree's menu both have them. The controls are in one row
//  when there is room, and in more when there isn't.
//
////////////////////////////////////////////////////////////////////////////////

class DiskChoiceForm
{
public:
    static constexpr int                kPickDip       = 165;
    static constexpr int                kNameDip       = 132;
    static constexpr int                kNameLabelDip  = 40;
    static constexpr int                kStarDip       = 12;
    static constexpr int                kRowDip        = 32;
    static constexpr int                kGapDip        = 8;
    static constexpr size_t             kMaxNameLength = 64;
    static constexpr const wchar_t    * kNewText       = L"New disk";

    using ChangeFn = std::function<void()>;
    using PlaceFn  = std::function<void (IDxuiControl & control, const RECT & rect)>;

    struct Setup
    {
        const IDxuiTheme   * theme     = nullptr;
        HWND                 hwnd      = nullptr;
        IDxuiTextRenderer  * renderer  = nullptr;
        DxuiHwndSource     * popupHost = nullptr;
    };

    //  The place of the next control in the rows from `left` to `right`.
    struct Flow
    {
        PlaceFn  place;
        int      left  = 0;
        int      right = 0;
        int      top   = 0;
        int      x     = 0;
        int      rowH  = 0;
        int      gap   = 0;
    };

    //  `diskId` is the disk that is picked at first, or empty for a new one.
    //  `onChange` is called after the user changes a control.
    void  Create (DxuiPanel & panel, const Setup & setup, const DiagnosticCatalogData & catalog, const std::string & diskId, ChangeFn onChange);
    void  Clear  ();

    bool  IsShown       () const { return m_pick != nullptr; }
    bool  IsNameField   (const IDxuiControl * control) const { return control != nullptr && control == m_name; }
    bool  TryGetChoice  (DiskChoice & outChoice) const;

    std::vector<IDxuiControl *>  GetStops () const;

    //  Places the controls and returns the place after them, for a button.
    Flow  Place (const PlaceFn & place, const DxuiDpiScaler & scaler, int left, int right, int top) const;

    //  Places a control after the last one, in the next row when it doesn't fit.
    static void  PlaceNext (Flow & flow, IDxuiControl & control, int widthPx);

    //  Starts the next row when the current one has less room than `widthPx`.
    static void  MakeRoom (Flow & flow, int widthPx);

    DxuiComboBox          * GetPick () const { return m_pick; }
    DxuiTextInput         * GetName () const { return m_name; }
    DxuiSegmentedControl  * GetSide () const { return m_side; }

private:
    void  OnPicked      (int index);
    void  ShowNameField ();

    std::vector<TestDisk>    m_disks;
    ChangeFn                 m_onChange;
    DxuiComboBox           * m_pick      = nullptr;
    DxuiLabel              * m_nameLabel = nullptr;
    DxuiLabel              * m_star      = nullptr;
    DxuiTextInput          * m_name      = nullptr;
    DxuiSegmentedControl   * m_side      = nullptr;
};
