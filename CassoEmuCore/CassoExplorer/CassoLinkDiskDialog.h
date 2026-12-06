#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/LinkDiskChoices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel
//
//  The CassoLink disks as radio options, each with its description, over a
//  row of the disk's sizes, side by side, then a row of the user's disk's
//  label, its dropdown and the Browse button, and,
//  for a disk saved to a file, a row of the file's path and its Browse
//  button. The user's disk's row is hidden for a disk that isn't made from
//  one of the user's. Each row's error, when it has one, is under it.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkDiskPanel : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    using MouseFn = std::function<void (const DxuiMouseEvent & ev)>;

    struct Parts
    {
        DxuiRadioGroup  * kinds      = nullptr;
        DxuiLabel       * sizeLabel  = nullptr;     // these two are null without a size row
        DxuiRadioGroup  * sizes      = nullptr;
        DxuiLabel       * label      = nullptr;
        DxuiComboBox    * disks      = nullptr;
        DxuiButton      * browse     = nullptr;
        DxuiFieldError  * diskError  = nullptr;
        DxuiLabel       * saveLabel  = nullptr;     // these four are null without a file to save
        DxuiTextInput   * savePath   = nullptr;
        DxuiButton      * saveBrowse = nullptr;
        DxuiFieldError  * saveError  = nullptr;
    };

    void  Init (const Parts & parts);

    //  Called with each mouse event before the controls are.
    void  SetOnMouse (MouseFn fn) { m_onMouse = std::move (fn); }

    void  Layout             (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    bool  OnMouse            (const DxuiMouseEvent & ev) override;
    bool  TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

    int   GetRequiredHeightPx (int widthPx) { return Arrange (RECT { 0, 0, widthPx, 0 }, m_scaler, false); }
    void  Relayout            () { Layout (GetBounds(), m_scaler); }

private:
    static constexpr int  kLabelWidthDip      = 100;
    static constexpr int  kOptionGapDip       = 8;
    static constexpr int  kSectionGapDip      = 14;
    static constexpr int  kSizeOptionWidthDip = 120;

    int  Arrange          (const RECT & bounds, const DxuiDpiScaler & scaler, bool place);
    int  PlaceRow         (DxuiLabel & label, IDxuiControl & field, DxuiButton & browse, const RECT & bounds, int top, const DxuiDpiScaler & scaler, bool place) const;
    int  PlaceSizes       (const RECT & bounds, int top, const DxuiDpiScaler & scaler, bool place);
    int  PlaceError       (DxuiFieldError & error, int fieldBottom, int left, int right, const DxuiDpiScaler & scaler, bool place) const;
    int  GetErrorHeightPx (const DxuiFieldError & error, int widthPx, const DxuiDpiScaler & scaler) const;

    Parts                      m_parts;
    DxuiDpiScaler              m_scaler;
    MouseFn                    m_onMouse;
    IDxuiTextRenderer        * m_text  = nullptr;      // as last measured with, for the errors' heights
    const IDxuiTheme         * m_theme = nullptr;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog
//
//  Write CassoLink disk to and Save CassoLink disk image: the CassoLink
//  disks, each disabled with the reason when it doesn't fit the connection
//  or drive. The disk's size is chosen for a file, and set by the drive
//  otherwise; it selects the file types offered. The ProDOS and SOS disks
//  are made from a disk of the user's, chosen from the disks of the size's
//  file types used before, newest first, by file name, or by Browse. A tip
//  over the dropdown, and over each row of its open list, has the disk's
//  full path. Saving to a file, the dialog also has the file's path, typed
//  or picked with its Browse button. The user's disk and the
//  path are checked as they change, each with its error under it, and the
//  confirm button is enabled only once both can be used. It ends the dialog
//  with the choice.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkDiskDialog : public DxuiDialogWindow
{
public:
    using BrowseFn = std::function<bool (HWND owner, LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioDisk)>;
    using CheckFn  = std::function<std::wstring (LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, const std::wstring & disk)>;
    using IsDirFn  = std::function<bool (const std::wstring & path)>;

    struct Request
    {
        std::wstring                          title;
        std::wstring                          confirm;
        bool                                  destructive = false;     // a red confirm button, for one that erases a disk
        std::vector<LinkDiskChoices::Choice>  choices;
        LinkDiskChoices::Size                 size        = LinkDiskChoices::Size::Disk525;
        bool                                  showSize    = true;      // false for a drive of neither size
        std::vector<std::wstring>             prodosHistory;
        std::vector<std::wstring>             sosHistory;
        BrowseFn                              browse;
        BrowseFn                              saveBrowse;              // set when the disk is saved to a file
        CheckFn                               checkDisk;               // why a user's disk can't be used, or nothing
        IsDirFn                               isDirectory;             // whether a path is a folder
    };

    struct Result
    {
        LinkDiskChoices::Kind  kind = LinkDiskChoices::Kind::AppleIIBoot;
        LinkDiskChoices::Size  size = LinkDiskChoices::Size::Disk525;
        std::wstring           usersDisk;
        std::wstring           savePath;
    };

    //  False when canceled or the dialog could not open.
    static bool  Choose (HWND owner, const IDxuiTheme * theme, const Request & request, Result & outResult);

    //  Why a path can't take the disk, or nothing: a full path to a file in
    //  a folder that exists, of a file type that stores the disk's size.
    static std::wstring  ValidateSavePath (const std::wstring & path, LinkDiskChoices::Size size, const IsDirFn & isDirectory);

protected:
    void  OnCreate      () override;
    void  OnDialogTick  () override;

private:
    static constexpr UINT  kTipTickMs = 50;

    void  ChooseKind    (int index);
    void  ChooseSize    ();
    void  ShowDisks     (const std::wstring & selected);
    void  ShowTip       (const DxuiMouseEvent & ev);
    void  ShowListTip   (int index);
    void  FitToContent  ();
    void  Revalidate    ();

    LinkDiskChoices::Kind        GetKind       () const;
    LinkDiskChoices::Size        GetSize       () const;
    std::vector<std::wstring>  & GetHistory    ();
    std::wstring                 GetChosenDisk () const;

    Request                      m_request;
    const IDxuiTheme           * m_theme        = nullptr;
    DxuiTooltip                  m_tip;
    bool                         m_listTip      = false;
    bool                         m_fitted       = false;
    Result                       m_result;
    bool                         m_confirmed    = false;
    DxuiRadioGroup               m_kinds;
    DxuiLabel                    m_sizeLabel;
    DxuiRadioGroup               m_sizes;
    std::vector<std::wstring>    m_shown;   // the disks in the dropdown: the history's of the size's file types
    DxuiLabel                    m_label;
    DxuiComboBox                 m_combo;
    DxuiButton                   m_browse;
    DxuiFieldError               m_diskError;
    DxuiLabel                    m_saveLabel;
    DxuiTextInput                m_savePath;
    DxuiButton                   m_saveBrowse;
    DxuiFieldError               m_saveError;
    DxuiFieldValidator           m_validator;
    std::wstring                 m_checkedDisk;   // the user's disk last checked
    LinkDiskChoices::Kind        m_checkedKind  = LinkDiskChoices::Kind::AppleIIBoot;
    LinkDiskChoices::Size        m_checkedSize  = LinkDiskChoices::Size::Disk525;
    std::wstring                 m_checkedError;   // and why it can't be used
    DxuiButton                 * m_ok           = nullptr;
    CassoLinkDiskPanel         * m_body         = nullptr;
};
