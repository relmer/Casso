#include "Pch.h"

#include "CassoExplorer/CassoLinkProDosDialog.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "Ui/FileBrowseModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosPanel::Init (DxuiLabel & note, DxuiLabel & label, DxuiComboBox & disks, DxuiButton & browse, DxuiFieldError & diskError)
{
    m_note      = &note;
    m_label     = &label;
    m_disks     = &disks;
    m_browse    = &browse;
    m_diskError = &diskError;

    Adopt (note);
    Adopt (label);
    Adopt (disks);
    Adopt (browse);
    Adopt (diskError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::InitSave
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosPanel::InitSave (DxuiLabel & label, DxuiTextInput & path, DxuiButton & browse, DxuiFieldError & saveError)
{
    m_saveLabel  = &label;
    m_savePath   = &path;
    m_saveBrowse = &browse;
    m_saveError  = &saveError;

    Adopt (label);
    Adopt (path);
    Adopt (browse);
    Adopt (saveError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::GetRequiredHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkProDosPanel::GetRequiredHeightPx()
{
    return Arrange (GetBounds(), m_scaler, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;

    Arrange (boundsDip, scaler, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkProDosPanel::OnMouse (const DxuiMouseEvent & ev)
{
    if (m_onMouse)
    {
        m_onMouse (ev);
    }

    if (m_disks->OnMouse (ev) || m_browse->OnMouse (ev))
    {
        return true;
    }

    return m_savePath != nullptr && (m_savePath->OnMouse (ev) || m_saveBrowse->OnMouse (ev));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::TryMeasureHeightPx
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkProDosPanel::TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx)
{
    RECT  bounds = { 0, 0, widthPx, 0 };



    m_text  = &text;
    m_theme = &theme;

    heightPx = Arrange (bounds, m_scaler, false);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::Arrange
//
//  Returns the height of the explanation and the rows under it.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkProDosPanel::Arrange (const RECT & bounds, const DxuiDpiScaler & scaler, bool place)
{
    HRESULT  hr       = S_OK;
    int      width    = bounds.right - bounds.left;
    float    widthDip = (float) width * (float) DxuiDpiScaler::kBaseDpi / (float) scaler.GetDpi();
    float    textDip  = 0.0f;
    int      noteH    = scaler.ToPx (ExplorerMetrics::kStackLabelHeightDip);
    int      gap      = scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int      field    = scaler.ToPx (ExplorerMetrics::kStackFieldHeightDip);
    int      fieldX   = bounds.left + scaler.ToPx (kLabelWidthDip);
    int      browseX  = bounds.right - scaler.ToPx (DxuiButtonRow::kButtonWidthDip);
    int      browseH  = scaler.ToPx (DxuiButtonRow::kButtonHeightDip);
    int      top      = 0;



    hr = m_note->MeasureWrappedDip (widthDip, textDip);

    if (SUCCEEDED (hr))
    {
        noteH = (std::max) (noteH, scaler.ToPx ((int) std::ceil (textDip)));
    }

    top = bounds.top + noteH + 3 * gap;

    if (place)
    {
        m_note->Layout   (RECT { bounds.left, bounds.top, bounds.right, bounds.top + noteH }, scaler);
        m_label->Layout  (RECT { bounds.left, top, fieldX, top + field }, scaler);
        m_disks->Layout  (RECT { fieldX, top, browseX - gap, top + field }, scaler);
        m_browse->Layout (RECT { browseX, top + (field - browseH) / 2, bounds.right, top + (field + browseH) / 2 }, scaler);
    }

    top = PlaceError (*m_diskError, top + field, fieldX, browseX - gap, scaler, place);

    if (m_savePath != nullptr)
    {
        top += gap;

        if (place)
        {
            m_saveLabel->Layout  (RECT { bounds.left, top, fieldX, top + field }, scaler);
            m_savePath->Layout   (RECT { fieldX, top, browseX - gap, top + field }, scaler);
            m_saveBrowse->Layout (RECT { browseX, top + (field - browseH) / 2, bounds.right, top + (field + browseH) / 2 }, scaler);
        }

        top = PlaceError (*m_saveError, top + field, fieldX, browseX - gap, scaler, place);
    }

    return top - bounds.top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::PlaceError
//
//  An error under a field, from left to right, at the field's bottom.
//  Returns the bottom of what is placed: the error's, or the field's when
//  there is no error.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkProDosPanel::PlaceError (DxuiFieldError & error, int fieldBottom, int left, int right, const DxuiDpiScaler & scaler, bool place) const
{
    int  top    = fieldBottom + (error.HasError() ? scaler.ToPx (ExplorerMetrics::kFormErrorTopDip) : 0);
    int  height = GetErrorHeightPx (error, right - left, scaler);



    if (place)
    {
        error.Layout (RECT { left, top, right, top + height }, scaler);
    }

    return error.HasError() ? top + height : fieldBottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosPanel::GetErrorHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkProDosPanel::GetErrorHeightPx (const DxuiFieldError & error, int widthPx, const DxuiDpiScaler & scaler) const
{
    if (!error.HasError())
    {
        return 0;
    }

    if (m_text == nullptr || m_theme == nullptr)
    {
        return scaler.ToPx (ExplorerMetrics::kFormErrorHeightDip);
    }

    return error.GetHeightPx (*m_text, *m_theme, scaler, widthPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::OnCreate
//
//  The confirm button has a click handler so the chosen disk is read
//  before the dialog ends.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosDialog::OnCreate()
{
    m_note.SetText (m_request.note);
    ExplorerTextStyles::Apply (m_note, ExplorerTextStyles::kFormLabel);
    m_note.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_label.SetText (L"ProDOS disk:");
    ExplorerTextStyles::Apply (m_label, ExplorerTextStyles::kFormLabel);
    m_label.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_combo.SetPopupHost (GetPopupHost());
    m_combo.SetElide     (DxuiElide::Middle);
    m_combo.SetOnHighlightChange ([this] (int index) { ShowListTip (index); });
    m_browse.SetLabel    (L"Browse...");

    m_tip.SetPopupHost (GetPopupHost());

    if (m_theme != nullptr)
    {
        m_tip.SetTheme (*m_theme);
    }

    m_body = CreateDialogContent<CassoLinkProDosPanel>();
    m_body->Init (m_note, m_label, m_combo, m_browse, m_diskError);
    m_body->SetOnMouse ([this] (const DxuiMouseEvent & ev) { ShowTip (ev); });

    if (m_request.saveBrowse)
    {
        m_saveLabel.SetText (L"Save as:");
        ExplorerTextStyles::Apply (m_saveLabel, ExplorerTextStyles::kFormLabel);
        m_saveLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

        m_savePath.SetMaxLength (MAX_PATH);
        m_savePath.SetOnChange  ([this] (const std::wstring &) { Revalidate(); });
        m_savePath.SetPlaceholder (L"C:\\Disks\\CassoLink.po");
        m_saveBrowse.SetLabel   (L"Browse...");

        m_saveBrowse.SetOnClick ([this]()
        {
            std::wstring  path = m_savePath.GetText();



            if (m_request.saveBrowse (GetHwnd(), path) && !path.empty())
            {
                m_savePath.SetText (path);
                Revalidate();
            }
        });

        m_body->InitSave (m_saveLabel, m_savePath, m_saveBrowse, m_saveError);
    }

    SetDialogTickIntervalMs (kTipTickMs);

    m_ok = AddDialogButton (m_request.confirm, IDOK);
    m_ok->SetVariant (m_request.destructive ? DxuiButton::Variant::Danger : DxuiButton::Variant::Default);
    m_cancel = AddDialogButton (L"Cancel", IDCANCEL);

    m_combo.SetSelect ([this] (int) { Revalidate(); });

    m_validator.AddField ([this]()
    {
        int  index = m_combo.GetSelectedIndex();



        if (index < 0 || index >= (int) m_disks.size() || !m_request.checkDisk)
        {
            return std::wstring();
        }

        if (_wcsicmp (m_checkedDisk.c_str(), m_disks[(size_t) index].c_str()) != 0)
        {
            m_checkedDisk  = m_disks[(size_t) index];
            m_checkedError = m_request.checkDisk (m_checkedDisk);
        }

        return m_checkedError;
    }, &m_diskError);

    if (m_request.saveBrowse)
    {
        m_validator.AddField ([this]()
        {
            return m_savePath.GetText().empty() ? std::wstring() : ValidateSavePath (m_savePath.GetText(), m_request.isDirectory);
        }, &m_saveError);
    }

    m_disks = m_request.history;
    ShowDisks (m_disks.empty() ? -1 : 0);

    m_browse.SetOnClick ([this]()
    {
        int           index = m_combo.GetSelectedIndex();
        std::wstring  disk  = (index >= 0 && index < (int) m_disks.size()) ? m_disks[(size_t) index] : std::wstring();



        if (m_request.browse && m_request.browse (GetHwnd(), disk) && !disk.empty())
        {
            std::erase_if (m_disks, [&disk] (const std::wstring & listed) { return _wcsicmp (listed.c_str(), disk.c_str()) == 0; });
            m_disks.insert (m_disks.begin(), disk);
            ShowDisks (0);
        }
    });

    m_ok->SetOnClick ([this]()
    {
        int  index = m_combo.GetSelectedIndex();



        if (index >= 0 && index < (int) m_disks.size() && m_ok->IsEnabled())
        {
            m_chosen         = m_disks[(size_t) index];
            m_savePathChosen = m_savePath.GetText();
            m_confirmed      = true;
            EndDialog (IDOK);
        }
    });

    SetInitialFocus (m_disks.empty() ? &m_browse : m_ok);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::Layout
//
//  The confirm button sits under the dropdown, its right edge with the
//  dropdown's and its height with Cancel's, and Cancel sits under Browse.
//  An erasing button, whose label has the drive, is as wide as the
//  dropdown; any other is as wide as Cancel.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosDialog::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    RECT  combo  = {};
    RECT  cancel = {};
    RECT  ok     = {};



    DxuiDialogWindow::Layout (boundsPx, scaler);

    if (m_ok != nullptr && m_cancel != nullptr)
    {
        combo  = m_combo.GetRect();
        cancel = m_cancel->GetBounds();

        ok.right  = combo.right;
        ok.left   = m_request.destructive ? combo.left : combo.right - (cancel.right - cancel.left);
        ok.top    = cancel.top;
        ok.bottom = cancel.bottom;

        m_ok->Layout (ok, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::ShowDisks
//
//  The dropdown lists the disks by file name, and the confirm button is
//  enabled once one is chosen.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosDialog::ShowDisks (int selected)
{
    std::vector<std::wstring>  files;



    for (const std::wstring & disk : m_disks)
    {
        files.push_back (std::filesystem::path (disk).filename().wstring());
    }

    m_combo.SetItems    (files);
    m_combo.SetSelected (selected);
    m_combo.SetEnabled  (!m_disks.empty());
    Revalidate();

    if (GetHwnd() != nullptr)
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::Revalidate
//
//  Each field's error goes under it, and the confirm button is enabled
//  once a disk that can be used is chosen and, when the new disk is saved
//  to a file, once a path that can take it is given. The window grows or
//  shrinks with the errors.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosDialog::Revalidate()
{
    bool  isValid      = m_validator.Revalidate();
    bool  isDiskChosen = m_combo.GetSelectedIndex() >= 0;
    bool  isPathGiven  = !m_request.saveBrowse || !m_savePath.GetText().empty();



    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (isValid && isDiskChosen && isPathGiven);
    }

    FitToContent();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::FitToContent
//
//  The buttons are at the window's bottom, so the window grows or shrinks
//  by the change in the rows' height, errors included. Nothing happens before the
//  rows are first laid out.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosDialog::FitToContent()
{
    RECT  content = {};
    RECT  window  = {};
    int   delta   = 0;



    if (m_body == nullptr || GetHwnd() == nullptr)
    {
        return;
    }

    content = m_body->GetBounds();

    if (content.bottom > content.top && content.right > content.left)
    {
        delta = m_body->GetRequiredHeightPx() - (int) (content.bottom - content.top);
    }

    if (delta != 0 && GetWindowRect (GetHwnd(), &window))
    {
        SetWindowPos (GetHwnd(), nullptr, 0, 0, window.right - window.left, window.bottom - window.top + delta,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::ValidateSavePath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoLinkProDosDialog::ValidateSavePath (const std::wstring & path, const IsDirFn & isDirectory)
{
    std::filesystem::path  file      (path);
    std::wstring           extension = file.extension().wstring();
    std::wstring           error;



    if (path.empty())
    {
        error = L"Enter where to save the disk.";
    }
    else if (!file.is_absolute())
    {
        error = L"Enter the full path, such as C:\\Disks\\CassoLink.po.";
    }
    else if (isDirectory && isDirectory (path))
    {
        error = L"This is a folder. Add a file name to the end.";
    }
    else if (!FileBrowseModel::IsValidFileName (file.filename().wstring()))
    {
        error = L"A file name cannot contain \\ / : * ? \" < > |, end in a period or a space, or be a name Windows reserves.";
    }
    else if (_wcsicmp (extension.c_str(), L".dsk") != 0 && _wcsicmp (extension.c_str(), L".po") != 0)
    {
        error = L"The file name must end in .dsk for a 5.25-inch disk or .po for a 3.5-inch disk.";
    }
    else if (isDirectory && !isDirectory (file.parent_path().wstring()))
    {
        error = L"This folder doesn't exist.";
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::ShowTip
//
//  With the pointer over the closed dropdown, the tip has the chosen
//  disk's full path; anywhere else, the tip is hidden.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosDialog::ShowTip (const DxuiMouseEvent & ev)
{
    int64_t  now   = (int64_t) GetTickCount64();
    int      index = m_combo.GetSelectedIndex();



    if (ev.kind != DxuiMouseEventKind::Move || m_combo.IsOpen())
    {
        return;
    }

    if (m_combo.HitTest (ev.positionDip.x, ev.positionDip.y) && index >= 0 && index < (int) m_disks.size())
    {
        m_tip.RequestShow (m_combo.GetRect(), m_disks[(size_t) index], now);
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::ShowListTip
//
//  With the list open, the tip under the pointer has the full path of the
//  row the pointer is over.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosDialog::ShowListTip (int index)
{
    int64_t  now     = (int64_t) GetTickCount64();
    POINT    pointer = {};



    if (m_combo.IsOpen() && index >= 0 && index < (int) m_disks.size() && DxuiTooltip::LocatePointer (GetHwnd(), pointer))
    {
        m_tip.RequestShowNowBelowPointer (pointer, m_disks[(size_t) index], now);
        m_listTip = true;
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::OnDialogTick
//
//  The tip opens and closes on its dwell timers, and is hidden once the
//  list is closed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkProDosDialog::OnDialogTick()
{
    int64_t  now = (int64_t) GetTickCount64();



    if (m_listTip && !m_combo.IsOpen())
    {
        m_tip.RequestHide (now);
        m_listTip = false;
    }

    m_tip.Tick (now);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::Choose
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkProDosDialog::Choose (HWND owner, const IDxuiTheme * theme, const Request & request, std::wstring & outDisk)
{
    std::wstring  savePath;



    return Choose (owner, theme, request, outDisk, savePath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDialog::Choose
//
//  With the file the new disk is saved to, when the request has saveBrowse.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkProDosDialog::Choose (HWND owner, const IDxuiTheme * theme, const Request & request, std::wstring & outDisk, std::wstring & outSavePath)
{
    HRESULT                   hr     = S_OK;
    CassoLinkProDosDialog     dialog;
    DxuiWindow::CreateParams  params;



    dialog.m_request = request;
    dialog.m_theme   = theme;

    params.title                    = request.title;
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 560, 240 };
    params.minSizeDip               = { 440, 180 };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return false;
    }

    dialog.SetTheme (theme);
    dialog.ShowModalDialog (IDCANCEL);

    outDisk     = dialog.m_chosen;
    outSavePath = dialog.m_savePathChosen;

    return dialog.m_confirmed;
}
