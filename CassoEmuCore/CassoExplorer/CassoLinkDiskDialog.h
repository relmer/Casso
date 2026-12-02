#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/LinkDiskChoices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel
//
//  The CassoLink disks as radio options, each with its description, over a
//  row of the user's disk's label, its dropdown and the Browse button. The
//  row is hidden for a disk that isn't made from one of the user's.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkDiskPanel : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    using MouseFn = std::function<void (const DxuiMouseEvent & ev)>;

    struct Parts
    {
        DxuiRadioGroup  * kinds  = nullptr;
        DxuiLabel       * label  = nullptr;
        DxuiComboBox    * disks  = nullptr;
        DxuiButton      * browse = nullptr;
    };

    void  Init (const Parts & parts);

    //  Called with each mouse event before the controls are.
    void  SetOnMouse (MouseFn fn) { m_onMouse = std::move (fn); }

    void  Layout             (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    bool  OnMouse            (const DxuiMouseEvent & ev) override;
    bool  TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

    int   GetRequiredHeightPx (int widthPx) { return Arrange (RECT { 0, 0, widthPx, 0 }, m_scaler, false); }

private:
    static constexpr int  kLabelWidthDip  = 100;
    static constexpr int  kBrowseWidthDip = 90;
    static constexpr int  kOptionGapDip   = 8;
    static constexpr int  kSectionGapDip  = 14;

    int  Arrange (const RECT & bounds, const DxuiDpiScaler & scaler, bool place);

    Parts          m_parts;
    DxuiDpiScaler  m_scaler;
    MouseFn        m_onMouse;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog
//
//  Write CassoLink disk to and Save CassoLink disk image: the CassoLink
//  disks, each disabled with the reason when it doesn't fit the connection
//  or drive. The ProDOS and SOS disks are made from a disk of the user's,
//  chosen from the disks used before, newest first, by file name, or by
//  Browse. A tip over the dropdown, and over each row of its open list, has
//  the disk's full path. The confirm button ends the dialog with the choice.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkDiskDialog : public DxuiDialogWindow
{
public:
    using BrowseFn = std::function<bool (HWND owner, LinkDiskChoices::Kind kind, std::wstring & ioDisk)>;

    struct Request
    {
        std::wstring                          title;
        std::wstring                          confirm;
        bool                                  destructive = false;     // a red confirm button, for one that erases a disk
        std::vector<LinkDiskChoices::Choice>  choices;
        std::vector<std::wstring>             prodosHistory;
        std::vector<std::wstring>             sosHistory;
        BrowseFn                              browse;
    };

    struct Result
    {
        LinkDiskChoices::Kind  kind = LinkDiskChoices::Kind::AppleIIBoot;
        std::wstring           usersDisk;
    };

    //  False when canceled or the dialog could not open.
    static bool  Choose (HWND owner, const IDxuiTheme * theme, const Request & request, Result & outResult);

protected:
    void  OnCreate      () override;
    void  OnDialogTick  () override;

private:
    static constexpr UINT  kTipTickMs = 50;

    void  ChooseKind    (int index);
    void  ShowDisks     (int selected);
    void  ShowTip       (const DxuiMouseEvent & ev);
    void  ShowListTip   (int index);
    void  FitToContent  ();

    LinkDiskChoices::Kind        GetKind    () const;
    std::vector<std::wstring>  & GetHistory ();

    Request                     m_request;
    const IDxuiTheme          * m_theme     = nullptr;
    DxuiTooltip                 m_tip;
    bool                        m_listTip   = false;
    bool                        m_fitted    = false;
    Result                      m_result;
    bool                        m_confirmed = false;
    DxuiRadioGroup              m_kinds;
    DxuiLabel                   m_label;
    DxuiComboBox                m_combo;
    DxuiButton                  m_browse;
    DxuiButton                * m_ok        = nullptr;
    CassoLinkDiskPanel        * m_body      = nullptr;
};
