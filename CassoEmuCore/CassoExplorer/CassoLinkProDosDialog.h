#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel
//
//  The explanation over a row of the ProDOS disk's label, its dropdown and
//  the Browse button, and, when the new disk is saved to a file, a row of
//  the file's label, its path and its Browse button.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkProDosPanel : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    using MouseFn = std::function<void (const DxuiMouseEvent & ev)>;

    void  Init     (DxuiLabel & note, DxuiLabel & label, DxuiComboBox & disks, DxuiButton & browse, DxuiFieldError & diskError);
    void  InitSave (DxuiLabel & label, DxuiTextInput & path, DxuiButton & browse, DxuiFieldError & saveError);

    //  The height of the explanation and the rows, with their errors.
    int   GetRequiredHeightPx ();

    //  Called with each mouse event before the controls are.
    void  SetOnMouse (MouseFn fn) { m_onMouse = std::move (fn); }

    void  Layout             (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    bool  OnMouse            (const DxuiMouseEvent & ev) override;
    bool  TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

private:
    static constexpr int  kLabelWidthDip = 100;

    int  Arrange          (const RECT & bounds, const DxuiDpiScaler & scaler, bool place);
    int  GetErrorHeightPx (const DxuiFieldError & error, int widthPx, const DxuiDpiScaler & scaler) const;
    int  PlaceError       (DxuiFieldError & error, int fieldBottom, int left, int right, const DxuiDpiScaler & scaler, bool place) const;

    DxuiLabel          * m_note       = nullptr;
    DxuiLabel          * m_label      = nullptr;
    DxuiComboBox       * m_disks      = nullptr;
    DxuiButton         * m_browse     = nullptr;
    DxuiLabel          * m_saveLabel  = nullptr;
    DxuiTextInput      * m_savePath   = nullptr;
    DxuiButton         * m_saveBrowse = nullptr;
    DxuiFieldError     * m_diskError  = nullptr;
    DxuiFieldError     * m_saveError  = nullptr;
    IDxuiTextRenderer  * m_text       = nullptr;
    const IDxuiTheme   * m_theme      = nullptr;
    DxuiDpiScaler        m_scaler;
    MouseFn              m_onMouse;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog
//
//  Chooses the user's ProDOS disk that the CassoLink virtual drives disk is
//  made from: a dropdown of the disks used before, newest first, by file
//  name, and Browse for another. A tip over the dropdown, and over each row
//  of its open list, has the disk's full path. With saveBrowse set, the
//  dialog also has the file the new disk is saved to, typed or picked with
//  its Browse button. The confirm button ends the dialog with the chosen
//  disk and file.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkProDosDialog : public DxuiDialogWindow
{
public:
    using BrowseFn = std::function<bool (HWND owner, std::wstring & ioDisk)>;
    using CheckFn  = std::function<std::wstring (const std::wstring & path)>;
    using IsDirFn  = std::function<bool (const std::wstring & path)>;

    struct Request
    {
        std::wstring               title;
        std::wstring               note;
        std::wstring               confirm;
        bool                       destructive = false;     // a red confirm button, for one that erases a disk
        std::vector<std::wstring>  history;
        BrowseFn                   browse;
        BrowseFn                   saveBrowse;              // set when the new disk is saved to a file
        CheckFn                    checkDisk;               // why a disk can't be used, or nothing
        IsDirFn                    isDirectory;             // whether a path is a folder
    };

    //  False when canceled or the dialog could not open; otherwise
    //  `outDisk` is the chosen disk.
    static bool  Choose (HWND owner, const IDxuiTheme * theme, const Request & request, std::wstring & outDisk);
    static bool  Choose (HWND owner, const IDxuiTheme * theme, const Request & request, std::wstring & outDisk, std::wstring & outSavePath);

    //  Why a path can't take the new disk, or nothing: it must be a full
    //  path to a .dsk or .po file in a folder that exists.
    static std::wstring  ValidateSavePath (const std::wstring & path, const IsDirFn & isDirectory);

public:
    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

protected:
    void  OnCreate      () override;
    void  OnDialogTick  () override;

private:
    static constexpr UINT  kTipTickMs = 50;

    void  ShowDisks     (int selected);
    void  ShowTip       (const DxuiMouseEvent & ev);
    void  ShowListTip   (int index);
    void  Revalidate    ();
    void  FitToContent  ();

    Request                     m_request;
    const IDxuiTheme          * m_theme     = nullptr;
    DxuiTooltip                 m_tip;
    bool                        m_listTip   = false;
    std::vector<std::wstring>   m_disks;
    std::wstring                m_chosen;
    std::wstring                m_savePathChosen;
    std::wstring                m_checkedDisk;          // the disk last checked
    std::wstring                m_checkedError;         // and why it can't be used
    bool                        m_confirmed = false;
    DxuiLabel                   m_note;
    DxuiLabel                   m_label;
    DxuiComboBox                m_combo;
    DxuiFieldError              m_diskError;
    DxuiFieldError              m_saveError;
    DxuiFieldValidator          m_validator;
    DxuiButton                  m_browse;
    DxuiLabel                   m_saveLabel;
    DxuiTextInput               m_savePath;
    DxuiButton                  m_saveBrowse;
    DxuiButton                * m_ok        = nullptr;
    DxuiButton                * m_cancel    = nullptr;
    CassoLinkProDosPanel      * m_body      = nullptr;
};
