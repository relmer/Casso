#include "Pch.h"

#include "CassoExplorer/CassoLinkDiskDialog.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "Ui/FileBrowseModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskPanel::Init (const Parts & parts)
{
    m_parts = parts;

    Adopt (*parts.kinds);

    if (parts.sizes != nullptr)
    {
        Adopt (*parts.sizeLabel);
        Adopt (*parts.sizes);
    }

    Adopt (*parts.label);
    Adopt (*parts.disks);
    Adopt (*parts.browse);
    Adopt (*parts.diskError);

    if (parts.savePath != nullptr)
    {
        Adopt (*parts.saveLabel);
        Adopt (*parts.savePath);
        Adopt (*parts.saveBrowse);
        Adopt (*parts.saveError);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;

    Arrange (boundsDip, scaler, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskPanel::OnMouse (const DxuiMouseEvent & ev)
{
    if (m_onMouse)
    {
        m_onMouse (ev);
    }

    return DxuiPanel::OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::TryMeasureHeightPx
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskPanel::TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx)
{
    m_text  = &text;
    m_theme = &theme;

    heightPx = GetRequiredHeightPx (widthPx);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::Arrange
//
//  Returns the height of the options and, under them, the size row when
//  there is one, the user's disk's row when it is visible and the file's
//  row when there is one, each with its error. Each option is as tall as
//  its description wraps.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkDiskPanel::Arrange (const RECT & bounds, const DxuiDpiScaler & scaler, bool place)
{
    int                           width       = bounds.right - bounds.left;
    int                           gap         = scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int                           fieldX      = bounds.left + scaler.ToPx (kLabelWidthDip);
    int                           browseX     = bounds.right - scaler.ToPx (DxuiButtonRow::kButtonWidthDip);
    int                           optGap      = scaler.ToPx (kOptionGapDip);
    int                           top         = bounds.top;
    int                           kindsBottom = 0;
    std::vector<DxuiRadioOption>  options     = m_parts.kinds->GetOptions();



    for (DxuiRadioOption & option : options)
    {
        int  height = DxuiRadioGroup::MeasureOptionHeightPx (option, width, scaler);

        option.rect = RECT { bounds.left, top, bounds.right, top + height };
        top        += height + optGap;
    }

    top -= options.empty() ? 0 : optGap;

    if (place)
    {
        m_parts.kinds->Layout (RECT { bounds.left, bounds.top, bounds.right, top }, scaler);
        m_parts.kinds->SetOptions (std::move (options));
    }

    kindsBottom = top;
    top        += scaler.ToPx (kSectionGapDip);

    if (m_parts.sizes != nullptr)
    {
        top = PlaceSizes (bounds, top, scaler, place) + scaler.ToPx (ExplorerMetrics::kStackGapDip);
    }

    if (m_parts.disks->IsVisible())
    {
        top = PlaceRow   (*m_parts.label, *m_parts.disks, *m_parts.browse, bounds, top, scaler, place);
        top = PlaceError (*m_parts.diskError, top, fieldX, browseX - gap, scaler, place);
        top += scaler.ToPx (ExplorerMetrics::kStackGapDip);
    }

    if (m_parts.savePath != nullptr)
    {
        top = PlaceRow   (*m_parts.saveLabel, *m_parts.savePath, *m_parts.saveBrowse, bounds, top, scaler, place);
        top = PlaceError (*m_parts.saveError, top, fieldX, browseX - gap, scaler, place);
        top += scaler.ToPx (ExplorerMetrics::kStackGapDip);
    }

    top -= scaler.ToPx (ExplorerMetrics::kStackGapDip);

    //  With no row under the options, there's no gap under them either.
    if (m_parts.sizes == nullptr && !m_parts.disks->IsVisible() && m_parts.savePath == nullptr)
    {
        top = kindsBottom;
    }

    return top - bounds.top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::PlaceSizes
//
//  The size label, then the sizes side by side in the field's column.
//  Returns the row's bottom.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkDiskPanel::PlaceSizes (const RECT & bounds, int top, const DxuiDpiScaler & scaler, bool place)
{
    int                           height  = scaler.ToPx (ExplorerMetrics::kStackFieldHeightDip);
    int                           fieldX  = bounds.left + scaler.ToPx (kLabelWidthDip);
    int                           width   = scaler.ToPx (kSizeOptionWidthDip);
    int                           left    = fieldX;
    std::vector<DxuiRadioOption>  options = m_parts.sizes->GetOptions();



    if (!place)
    {
        return top + height;
    }

    for (DxuiRadioOption & option : options)
    {
        option.rect = RECT { left, top, left + width, top + height };
        left       += width;
    }

    m_parts.sizeLabel->Layout (RECT { bounds.left, top, fieldX, top + height }, scaler);
    m_parts.sizes->Layout     (RECT { fieldX, top, left, top + height }, scaler);
    m_parts.sizes->SetOptions (std::move (options));

    return top + height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::PlaceRow
//
//  A label, its field, and the field's Browse button, as wide as the
//  dialog's buttons and centered on the field. Returns the row's bottom.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkDiskPanel::PlaceRow (DxuiLabel & label, IDxuiControl & field, DxuiButton & browse, const RECT & bounds, int top, const DxuiDpiScaler & scaler, bool place) const
{
    int  height  = scaler.ToPx (ExplorerMetrics::kStackFieldHeightDip);
    int  gap     = scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int  fieldX  = bounds.left + scaler.ToPx (kLabelWidthDip);
    int  browseX = bounds.right - scaler.ToPx (DxuiButtonRow::kButtonWidthDip);
    int  buttonH = scaler.ToPx (DxuiButtonRow::kButtonHeightDip);



    if (place)
    {
        label.Layout  (RECT { bounds.left, top, fieldX, top + height }, scaler);
        field.Layout  (RECT { fieldX, top, browseX - gap, top + height }, scaler);
        browse.Layout (RECT { browseX, top + (height - buttonH) / 2, bounds.right, top + (height + buttonH) / 2 }, scaler);
    }

    return top + height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::PlaceError
//
//  An error under a field, from left to right, at the field's bottom.
//  Returns the bottom of what is placed: the error's, or the field's when
//  there is no error.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkDiskPanel::PlaceError (DxuiFieldError & error, int fieldBottom, int left, int right, const DxuiDpiScaler & scaler, bool place) const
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
//  CassoLinkDiskPanel::GetErrorHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkDiskPanel::GetErrorHeightPx (const DxuiFieldError & error, int widthPx, const DxuiDpiScaler & scaler) const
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
//  CassoLinkDiskDialog::OnCreate
//
//  A disabled choice's reason follows its description, on the next line.
//  The first enabled choice is selected.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::OnCreate()
{
    std::vector<DxuiRadioOption>   options;
    CassoLinkDiskPanel::Parts      parts;
    int                            first   = LinkDiskChoices::FindFirstEnabled (m_request.choices);



    for (const LinkDiskChoices::Choice & choice : m_request.choices)
    {
        DxuiRadioOption  option;

        option.label       = choice.label;
        option.description = choice.enabled ? choice.description : choice.description + L"\n" + choice.reason;
        option.enabled     = choice.enabled;
        options.push_back (std::move (option));
    }

    m_kinds.SetOptions  (std::move (options));
    m_kinds.SetSelected (first);
    m_kinds.SetOnChange ([this] (int index) { ChooseKind (index); });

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

    if (m_request.showSize)
    {
        DxuiRadioOption  disk525;
        DxuiRadioOption  disk35;

        disk525.label = L"5.25\" 140K";
        disk35.label  = L"3.5\" 800K";

        m_sizeLabel.SetText (L"Disk size:");
        ExplorerTextStyles::Apply (m_sizeLabel, ExplorerTextStyles::kFormLabel);
        m_sizeLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

        m_sizes.SetOptions  ({ disk525, disk35 });
        m_sizes.SetSelected (m_request.size == LinkDiskChoices::Size::Disk35 ? 1 : 0);
        m_sizes.SetOnChange ([this] (int) { ChooseSize(); });

        parts.sizeLabel = &m_sizeLabel;
        parts.sizes     = &m_sizes;
    }

    parts.kinds     = &m_kinds;
    parts.label     = &m_label;
    parts.disks     = &m_combo;
    parts.browse    = &m_browse;
    parts.diskError = &m_diskError;

    m_combo.SetSelect ([this] (int) { Revalidate(); });

    if (m_request.saveBrowse)
    {
        m_saveLabel.SetText (L"Save as:");
        ExplorerTextStyles::Apply (m_saveLabel, ExplorerTextStyles::kFormLabel);
        m_saveLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

        m_savePath.SetMaxLength         (MAX_PATH);
        m_savePath.SetPlaceholderItalic (true);
        m_savePath.SetPlaceholder       (m_request.size == LinkDiskChoices::Size::Disk35 ? L"C:\\Disks\\CassoLink.po" : L"C:\\Disks\\CassoLink.dsk");
        m_savePath.SetOnChange          ([this] (const std::wstring &) { Revalidate(); });
        m_saveBrowse.SetLabel           (L"Browse...");

        m_saveBrowse.SetOnClick ([this]()
        {
            std::wstring  path = m_savePath.GetText();



            if (m_request.saveBrowse (GetHwnd(), GetKind(), GetSize(), path) && !path.empty())
            {
                m_savePath.SetText (path);
                Revalidate();
            }
        });

        parts.saveLabel  = &m_saveLabel;
        parts.savePath   = &m_savePath;
        parts.saveBrowse = &m_saveBrowse;
        parts.saveError  = &m_saveError;
    }

    m_body = CreateDialogContent<CassoLinkDiskPanel>();
    m_body->Init (parts);
    m_body->SetOnMouse ([this] (const DxuiMouseEvent & ev) { ShowTip (ev); });
    SetDialogTickIntervalMs (kTipTickMs);

    m_ok = AddDialogButton (m_request.confirm, IDOK);
    m_ok->SetVariant (m_request.destructive ? DxuiButton::Variant::Danger : DxuiButton::Variant::Default);
    AddDialogButton (L"Cancel", IDCANCEL);

    m_validator.AddField ([this]()
    {
        std::wstring  disk  = GetChosenDisk();
        bool          needs = LinkDiskChoices::NeedsUsersDisk (GetKind());



        if (!needs || disk.empty() || !m_request.checkDisk)
        {
            return std::wstring();
        }

        if (m_checkedKind != GetKind() || m_checkedSize != GetSize() || _wcsicmp (m_checkedDisk.c_str(), disk.c_str()) != 0)
        {
            m_checkedKind  = GetKind();
            m_checkedSize  = GetSize();
            m_checkedDisk  = disk;
            m_checkedError = m_request.checkDisk (m_checkedKind, m_checkedSize, m_checkedDisk);
        }

        return m_checkedError;
    }, &m_diskError);

    if (m_request.saveBrowse)
    {
        m_validator.AddField ([this]()
        {
            return m_savePath.GetText().empty() ? std::wstring() : ValidateSavePath (m_savePath.GetText(), GetSize(), m_request.isDirectory);
        }, &m_saveError);
    }

    m_browse.SetOnClick ([this]()
    {
        std::vector<std::wstring>  & history = GetHistory();
        std::wstring                 disk    = GetChosenDisk();



        if (m_request.browse && m_request.browse (GetHwnd(), GetKind(), GetSize(), disk) && !disk.empty())
        {
            std::erase_if (history, [&disk] (const std::wstring & listed) { return _wcsicmp (listed.c_str(), disk.c_str()) == 0; });
            history.insert (history.begin(), disk);
            ShowDisks (disk);
        }
    });

    m_ok->SetOnClick ([this]()
    {
        bool  needs = LinkDiskChoices::NeedsUsersDisk (GetKind());



        m_result.usersDisk = needs ? GetChosenDisk() : std::wstring();

        if (m_ok->IsEnabled() && (!needs || !m_result.usersDisk.empty()))
        {
            m_result.kind     = GetKind();
            m_result.size     = GetSize();
            m_result.savePath = m_savePath.GetText();
            m_confirmed       = true;
            EndDialog (IDOK);
        }
    });

    ChooseKind (first);

    SetInitialFocus (&m_kinds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::GetKind
//
////////////////////////////////////////////////////////////////////////////////

LinkDiskChoices::Kind CassoLinkDiskDialog::GetKind() const
{
    int  index = m_kinds.GetSelected();



    return (index >= 0 && index < (int) m_request.choices.size()) ? m_request.choices[(size_t) index].kind : LinkDiskChoices::Kind::AppleIIBoot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::GetSize
//
////////////////////////////////////////////////////////////////////////////////

LinkDiskChoices::Size CassoLinkDiskDialog::GetSize() const
{
    if (!m_request.showSize)
    {
        return m_request.size;
    }

    return (m_sizes.GetSelected() == 1) ? LinkDiskChoices::Size::Disk35 : LinkDiskChoices::Size::Disk525;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::GetChosenDisk
//
//  The full path of the disk chosen in the dropdown, or nothing.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoLinkDiskDialog::GetChosenDisk() const
{
    int  index = m_combo.GetSelectedIndex();



    return (index >= 0 && index < (int) m_shown.size()) ? m_shown[(size_t) index] : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::GetHistory
//
//  The disks used before for the chosen kind: SOS disks for the Apple ///
//  disk, ProDOS disks otherwise.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> & CassoLinkDiskDialog::GetHistory()
{
    return (GetKind() == LinkDiskChoices::Kind::Apple3Boot) ? m_request.sosHistory : m_request.prodosHistory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ChooseKind
//
//  The disk row is shown for a disk made from one of the user's, labeled
//  for its system, and the window fitted to it. A size the kind can't be is
//  disabled, and the other size chosen.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ChooseKind (int index)
{
    bool                          needs   = index >= 0 && LinkDiskChoices::NeedsUsersDisk (GetKind());
    std::vector<DxuiRadioOption>  options = m_sizes.GetOptions();



    m_label.SetText    (GetKind() == LinkDiskChoices::Kind::Apple3Boot ? L"SOS disk:" : L"ProDOS disk:");
    m_label.SetVisible (needs);
    m_combo.SetVisible (needs);
    m_browse.SetVisible (needs);

    if (m_request.showSize && options.size() == 2)
    {
        options[1].enabled = LinkDiskChoices::CanBeSize (GetKind(), LinkDiskChoices::Size::Disk35);
        m_sizes.SetOptions (std::move (options));

        if (!LinkDiskChoices::CanBeSize (GetKind(), GetSize()))
        {
            m_sizes.SetSelected (0);
            ChooseSize();
        }
    }

    ShowDisks (GetHistory().empty() ? std::wstring() : GetHistory().front());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ChooseSize
//
//  The dropdown lists the disks of the size's file types, keeping the one
//  chosen when it's still listed. A path whose file type can't store the
//  size gets the size's usual extension: .dsk for 140K, .po for 800K. A
//  140K boot disk gets .dsk in place of .po. A 140K ProDOS disk stays .po.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ChooseSize()
{
    std::filesystem::path  path    = m_savePath.GetText();
    bool                   is35    = GetSize() == LinkDiskChoices::Size::Disk35;
    bool                   badType = !LinkDiskChoices::IsSizeExtension (GetSize(), path.wstring());
    bool                   bootPo  = !is35 && GetKind() != LinkDiskChoices::Kind::ProDosVirtualDrives && _wcsicmp (path.extension().c_str(), L".po") == 0;



    if (m_request.saveBrowse)
    {
        m_savePath.SetPlaceholder (is35 ? L"C:\\Disks\\CassoLink.po" : L"C:\\Disks\\CassoLink.dsk");

        if (path.has_filename() && (badType || bootPo))
        {
            m_savePath.SetText (path.replace_extension (is35 ? L".po" : L".dsk").wstring());
        }
    }

    ShowDisks (GetChosenDisk());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ShowDisks
//
//  The dropdown lists the history's disks of the size's file types by file
//  name, with selected chosen when it's listed and the first disk
//  otherwise. The fields are checked again.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ShowDisks (const std::wstring & selected)
{
    std::vector<std::wstring>  files;
    int                        chosen = -1;



    m_shown.clear();

    for (const std::wstring & disk : GetHistory())
    {
        if (!m_request.showSize || LinkDiskChoices::IsSizeExtension (GetSize(), disk))
        {
            m_shown.push_back (disk);
            files.push_back (std::filesystem::path (disk).filename().wstring());
        }
    }

    for (size_t i = 0; i < m_shown.size() && chosen < 0; i++)
    {
        if (_wcsicmp (m_shown[i].c_str(), selected.c_str()) == 0)
        {
            chosen = (int) i;
        }
    }

    m_combo.SetItems    (files);
    m_combo.SetSelected (chosen >= 0 ? chosen : (m_shown.empty() ? -1 : 0));
    m_combo.SetEnabled  (!m_shown.empty());

    Revalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::Revalidate
//
//  Each field's error is under it. The confirm button is enabled once a
//  choice is made; for a disk made from one of the user's, a disk that can
//  be used is chosen; and, saving to a file, a path that can take it is
//  given. The window grows or shrinks with the errors.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::Revalidate()
{
    bool  isValid     = m_validator.Revalidate();
    bool  isKind      = m_kinds.GetSelected() >= 0;
    bool  isDisk      = !LinkDiskChoices::NeedsUsersDisk (GetKind()) || m_combo.GetSelectedIndex() >= 0;
    bool  isPathGiven = !m_request.saveBrowse || !m_savePath.GetText().empty();



    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (isValid && isKind && isDisk && isPathGiven);
    }

    FitToContent();

    //  The Tab order is sorted by position, so the rows are placed before
    //  it is rebuilt to include the rows visible now.
    if (GetHwnd() != nullptr && m_body != nullptr)
    {
        m_body->Relayout();
        RefreshFocusOrder (&m_kinds);
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ValidateSavePath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoLinkDiskDialog::ValidateSavePath (const std::wstring & path, LinkDiskChoices::Size size, const IsDirFn & isDirectory)
{
    std::filesystem::path  file      (path);
    std::wstring           error;



    if (path.empty())
    {
        error = L"Enter where to save the disk.";
    }
    else if (!file.is_absolute())
    {
        error = L"Enter the full path, such as C:\\Disks\\CassoLink.dsk.";
    }
    else if (isDirectory && isDirectory (path))
    {
        error = L"This is a folder. Add a file name to the end.";
    }
    else if (!FileBrowseModel::IsValidFileName (file.filename().wstring()))
    {
        error = L"A file name cannot contain \\ / : * ? \" < > |, end in a period or a space, or be a name Windows reserves.";
    }
    else if (!LinkDiskChoices::IsSizeExtension (size, path))
    {
        error = (size == LinkDiskChoices::Size::Disk35) ? L"This file type can't store an 800K disk." : L"This file type can't store a 140K disk.";
    }
    else if (isDirectory && !isDirectory (file.parent_path().wstring()))
    {
        error = L"This folder doesn't exist.";
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ShowTip
//
//  With the pointer over the closed dropdown, the tip has the chosen disk's
//  full path. Over the 3.5" size while the Apple /// disk is chosen, the tip
//  has why it's disabled. Anywhere else, the tip is hidden.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ShowTip (const DxuiMouseEvent & ev)
{
    int64_t                       now     = (int64_t) GetTickCount64();
    std::wstring                  disk    = GetChosenDisk();
    std::vector<DxuiRadioOption>  sizes   = m_sizes.GetOptions();
    bool                          overBig = false;



    if (ev.kind != DxuiMouseEventKind::Move || m_combo.IsOpen())
    {
        return;
    }

    if (m_request.showSize && sizes.size() == 2 && !LinkDiskChoices::CanBeSize (GetKind(), LinkDiskChoices::Size::Disk35))
    {
        POINT  pointer = { (LONG) ev.positionDip.x, (LONG) ev.positionDip.y };

        overBig = PtInRect (&sizes[1].rect, pointer) != FALSE;
    }

    if (overBig)
    {
        m_tip.RequestShow (sizes[1].rect, L"The Apple /// doesn't support 3.5\" drives.", now);
    }
    else if (m_combo.IsVisible() && m_combo.HitTest (ev.positionDip.x, ev.positionDip.y) && !disk.empty())
    {
        m_tip.RequestShow (m_combo.GetRect(), disk, now);
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ShowListTip
//
//  With the list open, the tip under the pointer has the full path of the
//  row the pointer is over.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ShowListTip (int index)
{
    int64_t  now     = (int64_t) GetTickCount64();
    POINT    pointer = {};



    if (m_combo.IsOpen() && index >= 0 && index < (int) m_shown.size() && DxuiTooltip::LocatePointer (GetHwnd(), pointer))
    {
        m_tip.RequestShowNowBelowPointer (pointer, m_shown[(size_t) index], now);
        m_listTip = true;
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::FitToContent
//
//  The window grows or shrinks so the buttons, anchored to its bottom, sit
//  just under the content.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::FitToContent()
{
    RECT  content = {};
    RECT  window  = {};
    int   delta   = 0;



    if (m_body == nullptr || GetHwnd() == nullptr)
    {
        return;
    }

    content = m_body->GetBounds();

    if (content.bottom <= content.top || content.right <= content.left)
    {
        return;
    }

    delta = m_body->GetRequiredHeightPx (content.right - content.left) - (int) (content.bottom - content.top);

    if (delta != 0 && GetWindowRect (GetHwnd(), &window))
    {
        SetWindowPos (GetHwnd(), nullptr, 0, 0, window.right - window.left, window.bottom - window.top + delta,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::OnDialogTick
//
//  The window is fitted once the content has its first layout. The tip
//  opens and closes on its dwell timers, and is hidden once the list is
//  closed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::OnDialogTick()
{
    int64_t  now = (int64_t) GetTickCount64();



    if (!m_fitted && m_body != nullptr && m_body->GetBounds().bottom > m_body->GetBounds().top)
    {
        m_fitted = true;
        FitToContent();
    }

    if (m_listTip && !m_combo.IsOpen())
    {
        m_tip.RequestHide (now);
        m_listTip = false;
    }

    m_tip.Tick (now);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::Choose
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskDialog::Choose (HWND owner, const IDxuiTheme * theme, const Request & request, Result & outResult)
{
    HRESULT                   hr     = S_OK;
    CassoLinkDiskDialog       dialog;
    DxuiWindow::CreateParams  params;



    dialog.m_request = request;
    dialog.m_theme   = theme;

    params.title                    = request.title;
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 560, 360 };
    params.minSizeDip               = { 440, 200 };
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

    if (dialog.m_confirmed)
    {
        outResult = dialog.m_result;
    }

    return dialog.m_confirmed;
}
