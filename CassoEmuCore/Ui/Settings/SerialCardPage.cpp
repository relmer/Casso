#include "Pch.h"

#include "Ui/Settings/SerialCardPage.h"
#include "Ui/Settings/SettingsInfoTip.h"
#include "Ui/Settings/SettingsPanelState.h"




// Layout metrics (DIP), matching the Printing page.
static constexpr int    s_kRowHeightDp     = 28;
static constexpr int    s_kDropdownWidthDp = 260;
static constexpr int    s_kButtonWidthDp   = 130;
static constexpr int    s_kSectionGapDp    = 14;
static constexpr int    s_kRowGapDp        = 8;
static constexpr int    s_kPagePadDp       = 16;
static constexpr int    s_kNoteHeightDp    = 36;     // two lines of note text
static constexpr float  s_kNoteFontDp      = 12.0f;
static constexpr int    s_kRestoreWidthDp  = 130;    // as the Storage page's Restore defaults
static constexpr int    s_kToggleWidthDp   = 80;

static constexpr SscSetting  s_kAllSettings[] =
{
    SscSetting::Mode,     SscSetting::BaudRate, SscSetting::DataFormat, SscSetting::StopBits,  SscSetting::Parity,
    SscSetting::CrDelay,  SscSetting::LineWidth, SscSetting::LineFeed,  SscSetting::Interrupts, SscSetting::ClearToSend,
};
static constexpr LPCWSTR s_kpszSwitchesNote = L"The card's DIP switches reflect the settings above, and vice versa.";





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT SerialCardPage::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::SerialCardPage
//
//  Every widget is a member, adopted into the page's tree here; Layout
//  positions them and hides the rows the selected mode does not use.
//
////////////////////////////////////////////////////////////////////////////////

SerialCardPage::SerialCardPage (std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    Adopt (m_firmwareBanner);
    Adopt (m_listenBanner);
    m_listenBanner.SetSeverity (DxuiInfoBar::Severity::Warning);
    m_listenBanner.SetVisible  (false);
    Adopt (m_download);

    for (int i = 0; i < kMaxRows; ++i)
    {
        Adopt (m_rowLabels[i]);
        Adopt (m_rowTips[i]);
        Adopt (m_rowCombos[i]);

        // Wired once, by row: Rebuild changes the setting in a row but never
        // replaces a handler, which could be running when it is called.
        m_rowCombos[i].SetSelect ([this, i] (int picked) { OnRowPicked (i, picked); });
        m_rowCombos[i].SetElide  (DxuiElide::Tail);
        Adopt (m_rowToggles[i]);
        m_rowToggles[i].SetOnChange ([this, i] (bool checked) { OnRowPicked (i, checked ? 1 : 0); });
    }

    for (int i = 0; i < kMaxRows; ++i)
    {
        Adopt (m_rowNotes[i]);
        m_rowNotes[i].SetTextRole   (DxuiTextRole::Muted);
        m_rowNotes[i].SetFontSizeDip (s_kNoteFontDp);
    }

    Adopt (m_switchesView);
    Adopt (m_switchesNote);

    m_switchesNote.SetTextRole    (DxuiTextRole::Muted);
    m_switchesNote.SetFontSizeDip (s_kNoteFontDp);
    m_switchesNote.SetText        (s_kpszSwitchesNote);
    m_switchesNote.SetTextAlign   (DxuiTextHAlign::Right, DxuiTextVAlign::Center);
    m_switchesView.SetOnToggle  ([this] (SscBank bank, int number) { OnSwitchToggled (bank, number); });

    // After the view, so their focus rings draw over its switches.
    for (int i = 0; i < kSwitchStopCount; ++i)
    {
        Adopt (m_switchStops[i]);
        m_switchStops[i].SetSwitch (&m_switchesView, (i < SscSwitches::kSwitchesPerBank) ? SscBank::Sw1 : SscBank::Sw2, i % SscSwitches::kSwitchesPerBank + 1);
    }

    m_attachment.AdoptInto (*this);
    Adopt (m_restore);

    m_attachment.SetOnChange        ([this] (const SerialAttachmentChoice & choice) { OnAttachmentChanged (choice); });
    m_attachment.SetOnLayoutChanged ([this] () { Relayout(); });
    m_restore.SetOnClick            ([this] () { OnRestoreDefaults(); });
    m_download.SetOnClick ([this] ()
    {
        if (m_onDownload)
        {
            m_onDownload();
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::SetState
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::SetState (SettingsPanelState * state)
{
    m_state = state;
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::SetPopupHost
//
//  Layout measures the labels with the host's renderer.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::SetPopupHost (DxuiHwndSource * host)
{
    m_popupHost = host;

    for (int i = 0; i < kMaxRows; ++i)
    {
        m_rowCombos[i].SetPopupHost (host);
        m_rowTips[i].SetPopupHost   (host);
    }

    m_switchesView.SetPopupHost (host);
    m_attachment.SetPopupHost   (host);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::SetFirmwareStatus
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::SetFirmwareStatus (const std::wstring & text, bool offerDownload)
{
    m_firmwareBanner.SetText     (text);
    m_firmwareBanner.SetSeverity (offerDownload ? DxuiInfoBar::Severity::Warning
                                                : DxuiInfoBar::Severity::Info);
    m_firmwareBanner.SetVisible  (offerDownload);
    m_offerDownload = offerDownload;
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::Layout
//
//  The firmware banner first, since its height follows its text; then the
//  switch settings for the selected mode, each followed by its note when it
//  has one, the drawing of the switches, and the serial connector with its
//  note and options. Rows the mode does not use are hidden.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    int   pad          = scaler.ToPx (s_kPagePadDp);
    int   rowHeight    = scaler.ToPx (s_kRowHeightDp);
    int   labelWidth   = (m_labelPx > 0) ? m_labelPx : GetLabelColumnPx (scaler);
    int   buttonWidth  = scaler.ToPx (s_kButtonWidthDp);
    int   sectionGap   = scaler.ToPx (s_kSectionGapDp);
    int   rowGap       = scaler.ToPx (s_kRowGapDp);
    int   noteHeight   = scaler.ToPx (s_kNoteHeightDp);
    int   x            = rect.left + pad;
    int   y            = rect.top  + pad;
    int   controlsX    = x + labelWidth;
    int   dropWidth    = (int) rect.right - pad - controlsX;
    int   switchWidth  = scaler.ToPx (SscSwitchesView::kWidthDip);
    int   toggleWidth  = scaler.ToPx (s_kToggleWidthDp);
    int   bannerWidth  = (rect.right - rect.left) - pad * 2;
    int   bannerHeight = 0;
    int   listenHeight = 0;
    int   attachNoteH  = 0;



    m_hasLayout  = true;
    m_lastRect   = rect;
    m_lastScaler = scaler;

    // Every drop-down runs to the page's right padding. Notes wrap there and
    // the switches line up with it.
    bannerWidth  = std::min (bannerWidth, controlsX + dropWidth - x);
    bannerHeight = static_cast<int> (std::ceil (m_firmwareBanner.GetPreferredHeightPx (static_cast<float> (bannerWidth), scaler)));

    // Only when the firmware is missing, beside its download button.
    if (m_offerDownload)
    {
        m_firmwareBanner.Layout (MakeRect (x, y, bannerWidth, bannerHeight), scaler);
        y += bannerHeight + rowGap;
    }

    if (m_listenBanner.IsVisible())
    {
        listenHeight = static_cast<int> (std::ceil (m_listenBanner.GetPreferredHeightPx (static_cast<float> (bannerWidth), scaler)));
        m_listenBanner.Layout (MakeRect (x, y, bannerWidth, listenHeight), scaler);
        y += listenHeight + rowGap;
    }

    m_download.SetLabel   (L"Download firmware");
    m_download.SetVisible (m_offerDownload);
    m_download.Layout     (MakeRect (x, y, buttonWidth, rowHeight), scaler);

    if (m_offerDownload)
    {
        y += rowHeight + sectionGap;
    }

    for (int i = 0; i < kMaxRows; ++i)
    {
        bool          used    = i < GetRowCount();
        bool          hasNote = used && !m_rowNoteText[i].empty();
        bool          isOnOff = used && SscSettingsModel::IsOnOff (m_rowSettings[static_cast<size_t> (i)]);
        std::wstring  tip     = used ? SscSettingsModel::GetInfoTip (m_rowSettings[static_cast<size_t> (i)]) : std::wstring();

        m_rowLabels[i].SetVisible (used);
        m_rowCombos[i].SetVisible (used && !isOnOff);
        m_rowToggles[i].SetVisible (used && isOnOff);
        m_rowNotes[i].SetVisible  (hasNote);
        m_rowTips[i].SetVisible   (!tip.empty());

        if (used)
        {
            m_rowLabels[i].SetText (SscSettingsModel::GetLabel (m_rowSettings[static_cast<size_t> (i)]) + L":");
            m_rowLabels[i].SetRect (MakeRect (x, y, labelWidth, rowHeight));
            m_rowTips[i].SetText   (tip);
            m_rowTips[i].SetRect   (SettingsInfoTip::GetRect (m_rowLabels[i], scaler, GetMeasuringRenderer()));
            m_rowCombos[i].SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
            m_rowToggles[i].SetRect (MakeRect (controlsX, y, toggleWidth, rowHeight));
            y += rowHeight + rowGap;
        }

        if (hasNote)
        {
            m_rowNotes[i].SetText (m_rowNoteText[i]);
            noteHeight = GetNoteHeightPx (m_rowNoteText[i], bannerWidth, scaler);
            m_rowNotes[i].SetRect (MakeRect (x, y, bannerWidth, noteHeight));
            y += noteHeight + sectionGap;
        }

        m_rowLabels[i].Layout (m_rowLabels[i].GetBounds(), scaler);
        m_rowTips[i].Layout (m_rowTips[i].GetBounds(), scaler);
        m_rowCombos[i].Layout (m_rowCombos[i].GetBounds(), scaler);
        m_rowToggles[i].Layout (m_rowToggles[i].GetBounds(), scaler);
        m_rowNotes[i].Layout (m_rowNotes[i].GetBounds(), scaler);
    }

    // Right-aligned with the drop-downs, with the note about them under them.
    {
        int   switchesX   = std::max (x, controlsX + dropWidth - switchWidth);
        int   switchesH   = scaler.ToPx (SscSwitchesView::kHeightDip);
        int   switchNoteH = GetNoteHeightPx (s_kpszSwitchesNote, bannerWidth, scaler);

        m_switchesView.Layout  (MakeRect (switchesX, y, switchWidth, switchesH), scaler);
        m_switchesNote.SetRect (MakeRect (x, y + switchesH + rowGap, bannerWidth, switchNoteH));
        m_switchesNote.Layout  (m_switchesNote.GetBounds(), scaler);
        y += switchNoteH + rowGap;
    }

    for (const SscSwitchArtSwitch & sw : m_switchesView.GetArt().switches)
    {
        int  stop = (sw.bank == SscBank::Sw1 ? 0 : SscSwitches::kSwitchesPerBank) + sw.number - 1;

        m_switchStops[stop].Layout (MakeRect ((int) sw.slot.x, (int) sw.slot.y, (int) std::ceil (sw.slot.w), (int) std::ceil (sw.slot.h)), scaler);
    }

    y += scaler.ToPx (SscSwitchesView::kHeightDip) + sectionGap;

    // The connector's note wraps to the page's width under the drop-down.
    attachNoteH = GetNoteHeightPx (m_attachment.GetNote(), dropWidth, scaler);
    y           = m_attachment.Layout (x, y, labelWidth, dropWidth, { rowHeight, rowGap, sectionGap, attachNoteH, dropWidth }, scaler);
    y          += sectionGap;

    // At the bottom left, because it restores the whole page.
    y = std::max (y, (int) rect.bottom - pad - rowHeight);
    m_restore.SetLabel (L"Restore defaults");
    m_restore.Layout   (MakeRect (x, y, scaler.ToPx (s_kRestoreWidthDp), rowHeight), scaler);

    DxuiPanel::SetBounds (rect);
    SetContentHeightPx (GetLowestChildBottomPx() + pad - rect.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::GetMeasuringRenderer
//
//  The popup host's renderer, fetched on every call because the host
//  rebuilds it after a device loss. Null before the host creates one.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiTextRenderer * SerialCardPage::GetMeasuringRenderer() const
{
    return (m_popupHost != nullptr) ? m_popupHost->GetTextRenderer() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::GetMinWidthPx
//
//  The label column, then the widest of: each of the mode's dropdowns and the
//  connector's, at its longest item; a toggle. The switches start at the
//  left edge when the label column and the controls are narrower than they
//  are, so they are measured alone.
//
////////////////////////////////////////////////////////////////////////////////

int SerialCardPage::GetMinWidthPx (const DxuiDpiScaler & scaler)
{
    DxuiComboBox  & attach = m_attachment.GetAttachDropdown();
    int             need   = scaler.ToPx (s_kToggleWidthDp);



    for (int i = 0; i < GetRowCount(); ++i)
    {
        if (!SscSettingsModel::IsOnOff (m_rowSettings[static_cast<size_t> (i)]))
        {
            m_rowCombos[i].Layout (m_rowCombos[i].GetBounds(), scaler);
            need = std::max (need, m_rowCombos[i].GetWidthForItemsPx());
        }
    }

    attach.Layout (attach.GetBounds(), scaler);
    need = std::max (need, attach.GetWidthForItemsPx());

    return std::max (GetLabelColumnPx (scaler) + need, scaler.ToPx (SscSwitchesView::kWidthDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::GetLargestMinWidthPx
//
//  GetMinWidthPx over every mode, whichever one is selected, so a host can
//  size for the card once. Each mode's label column is measured with its
//  info tips, and its dropdowns at their longest choice, "Custom" included.
//  The labels are measured without a renderer, so the result is the same
//  before the host has one. The widest label column and drop-down are saved
//  for GetNoteWidthPx.
//
////////////////////////////////////////////////////////////////////////////////

int SerialCardPage::GetLargestMinWidthPx (const DxuiDpiScaler & scaler)
{
    constexpr int  kLabelGapDp  = 12;
    constexpr int  kLabelSlopPx = 2;



    DxuiComboBox        & attach       = m_attachment.GetAttachDropdown();
    std::vector<wstring>  attachLabels = attach.GetItems();
    SscSwitches           switches     = SscSwitches::MakeDefault();
    DxuiLabel             probe;
    int                   tipReach     = scaler.ToPx (SettingsInfoTip::kGapDp) + (int) std::ceil (scaler.ToPxf (DxuiInfoTip::kGlyphDip));
    int                   base         = scaler.ToPx (s_kToggleWidthDp);
    int                   largest      = scaler.ToPx (SscSwitchesView::kWidthDip);
    int                   widestPx     = 0;
    int                   widestCol    = 0;
    float                 attachPx     = 0.0f;
    float                 attachDip    = 0.0f;
    HRESULT               hr           = S_OK;



    attach.Layout (attach.GetBounds(), scaler);

    for (const wstring & label : attachLabels)
    {
        attachPx = std::max (attachPx, attach.MeasureTextPx (label));
    }

    widestPx = attach.GetWidthForTextPx (attachPx, true);
    base     = std::max (base, widestPx);

    for (const wstring & label : m_attachment.GetRowLabels())
    {
        float  widthDip = 0.0f;

        hr = DxuiTextRenderer::MeasureLineDip (label.c_str(), probe.GetFontSizeDip(), DxuiTheme::kBodyFace, DxuiFontWeight::Normal, widthDip);
        IGNORE_RETURN_VALUE (hr, S_OK);

        attachDip = std::max (attachDip, widthDip);
    }

    for (int mode = 0; mode < 4; ++mode)
    {
        int    need     = base;
        int    columnPx = 0;
        float  labelPx  = scaler.ToPxf (attachDip);

        SscSettingsModel::ApplyChoice (SscSetting::Mode, mode, switches);

        for (SscSetting setting : SscSettingsModel::GetSettings (switches.GetMode()))
        {
            wstring  label    = SscSettingsModel::GetLabel (setting) + L":";
            float    widthDip = 0.0f;
            float    textPx   = attach.MeasureTextPx (L"Custom");

            hr = DxuiTextRenderer::MeasureLineDip (label.c_str(), probe.GetFontSizeDip(), DxuiTheme::kBodyFace, DxuiFontWeight::Normal, widthDip);
            IGNORE_RETURN_VALUE (hr, S_OK);

            labelPx = std::max (labelPx, scaler.ToPxf (widthDip) + (SscSettingsModel::GetInfoTip (setting).empty() ? 0.0f : (float) tipReach));

            if (SscSettingsModel::IsOnOff (setting))
            {
                continue;
            }

            for (const wstring & choice : SscSettingsModel::GetChoices (setting))
            {
                textPx = std::max (textPx, attach.MeasureTextPx (choice));
            }

            widestPx = std::max (widestPx, attach.GetWidthForTextPx (textPx, true));
            need     = std::max (need, widestPx);
        }

        columnPx  = (int) std::ceil (labelPx) + kLabelSlopPx + scaler.ToPx (kLabelGapDp);
        widestCol = std::max (widestCol, columnPx);
        largest   = std::max (largest, columnPx + need);
    }

    m_widestLabelPx    = widestCol;
    m_widestDropdownPx = widestPx;

    return largest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::GetLabelColumnPx
//
//  Wide enough that no row's label wraps, with its info tip after it where
//  it has one, and then the gap before the controls. Only the selected
//  mode's rows are measured, so the dropdowns get the rest of the width.
//
////////////////////////////////////////////////////////////////////////////////

int SerialCardPage::GetLabelColumnPx (const DxuiDpiScaler & scaler) const
{
    constexpr int  kLabelGapDp = 12;



    IDxuiTextRenderer  * text     = GetMeasuringRenderer();
    int                  tipReach = scaler.ToPx (SettingsInfoTip::kGapDp) + (int) std::ceil (scaler.ToPxf (DxuiInfoTip::kGlyphDip));
    int                  widest   = 0;
    DxuiLabel            probe;



    for (int i = 0; i < GetRowCount(); i++)
    {
        SscSetting  setting = m_rowSettings[static_cast<size_t> (i)];
        int         width   = 0;

        probe.SetText (SscSettingsModel::GetLabel (setting) + L":");
        width = SettingsInfoTip::MeasureLabelPx (probe, scaler, text);

        if (!SscSettingsModel::GetInfoTip (setting).empty())
        {
            width += tipReach;
        }

        widest = std::max (widest, width);
    }

    for (const wstring & label : m_attachment.GetRowLabels())
    {
        probe.SetText (label);
        widest = std::max (widest, SettingsInfoTip::MeasureLabelPx (probe, scaler, text));
    }

    return widest + scaler.ToPx (kLabelGapDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::GetLargestHeightPx
//
//  Laid out as Layout does: the firmware banner when visible, every mode's
//  rows and notes, the switches, the connector in its tallest attachment,
//  and Restore defaults.
//
////////////////////////////////////////////////////////////////////////////////

int SerialCardPage::GetLargestHeightPx (const DxuiDpiScaler & scaler, int widthPx) const
{
    int          pad        = scaler.ToPx (s_kPagePadDp);
    int          rowHeight  = scaler.ToPx (s_kRowHeightDp);
    int          sectionGap = scaler.ToPx (s_kSectionGapDp);
    int          rowGap     = scaler.ToPx (s_kRowGapDp);
    int          noteWidth  = GetNoteWidthPx (scaler, widthPx);
    int          attachW    = (m_widestDropdownPx > 0) ? m_widestDropdownPx : noteWidth;
    int          rowsPx     = 0;
    int          height     = pad;
    SscSwitches  switches   = SscSwitches::MakeDefault();
    auto         noteHeight = [&] (const std::wstring & note) { return GetNoteHeightPx (note, attachW, scaler); };



    if (m_offerDownload)
    {
        height += (int) std::ceil (m_firmwareBanner.GetPreferredHeightPx ((float) noteWidth, scaler)) + rowGap + rowHeight + sectionGap;
    }

    for (int mode = 0; mode < 4; ++mode)
    {
        int  modePx = 0;

        SscSettingsModel::ApplyChoice (SscSetting::Mode, mode, switches);

        for (SscSetting setting : SscSettingsModel::GetSettings (switches.GetMode()))
        {
            std::wstring  note = SscSettingsModel::GetNote (setting, switches);

            modePx += rowHeight + rowGap;

            if (!note.empty())
            {
                modePx += GetNoteHeightPx (note, noteWidth, scaler) + sectionGap;
            }
        }

        rowsPx = std::max (rowsPx, modePx);
    }

    height += rowsPx;
    height += scaler.ToPx (SscSwitchesView::kHeightDip) + rowGap + GetNoteHeightPx (s_kpszSwitchesNote, noteWidth, scaler) + rowGap + sectionGap;
    height += m_attachment.GetLargestHeightPx ({ rowHeight, rowGap, sectionGap, 0, attachW }, noteHeight) + sectionGap;
    height += rowHeight + pad;

    return height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::GetNoteWidthPx
//
//  The widest label column and drop-down of any mode. The columns last set
//  with SetColumnsPx are not used, since they are another card's while that
//  card is selected.
//
////////////////////////////////////////////////////////////////////////////////

int SerialCardPage::GetNoteWidthPx (const DxuiDpiScaler & scaler, int widthPx) const
{
    int  inside = widthPx - 2 * scaler.ToPx (s_kPagePadDp);



    if (m_widestDropdownPx <= 0)
    {
        return inside;
    }

    return std::min (inside, m_widestLabelPx + m_widestDropdownPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::GetNoteHeightPx
//
//  The height of `note` wrapped to `widthPx`, measured, or two lines when
//  there is no renderer to measure with yet or no width to wrap to.
//
////////////////////////////////////////////////////////////////////////////////

int SerialCardPage::GetNoteHeightPx (const std::wstring & note, int widthPx, const DxuiDpiScaler & scaler) const
{
    HRESULT              hr      = S_OK;
    IDxuiTextRenderer  * text    = GetMeasuringRenderer();
    float                outW    = 0.0f;
    float                outH    = 0.0f;



    if (text == nullptr || widthPx <= 0)
    {
        return scaler.ToPx (s_kNoteHeightDp);
    }

    hr = text->MeasureStringWrapped (note.c_str(), scaler.ToPxf (s_kNoteFontDp), DxuiTheme::GetUiFace(), (float) widthPx, outW, outH);

    if (FAILED (hr) || outH <= 0.0f)
    {
        return scaler.ToPx (s_kNoteHeightDp);
    }

    return (int) std::ceil (outH);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::GetDropdownWidthPx
//
//  One width for every drop-down, so they line up: wide enough for the
//  longest item any setting in any mode lists, so the width doesn't change
//  with the mode, and never past `maxPx`, where a long item is cut short with
//  an ellipsis.
//
////////////////////////////////////////////////////////////////////////////////

int SerialCardPage::GetDropdownWidthPx (const DxuiDpiScaler & scaler, int maxPx) const
{
    IDxuiTextRenderer  * text  = GetMeasuringRenderer();
    int                  width = 0;
    DxuiComboBox         probe;



    if (text == nullptr)
    {
        return std::min (scaler.ToPx (s_kDropdownWidthDp), maxPx);
    }

    probe.Layout (RECT {}, scaler);

    for (SscSetting setting : s_kAllSettings)
    {
        probe.SetItems (SscSettingsModel::GetChoices (setting));
        width = std::max (width, (int) std::ceil (probe.GetFitWidthPx (*text)));
    }

    width = std::max (width, (int) std::ceil (m_attachment.GetAttachFitWidthPx (*text)));

    return std::min (width, maxPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::Rebuild
//
//  Syncs the widgets to the staged slot entry: the settings the mode offers,
//  their choices, and the connector's attachment.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::Rebuild()
{
    SscSwitches  switches = ReadStagedSwitches();



    m_rowSettings = SscSettingsModel::GetSettings (switches.GetMode());

    for (int i = 0; i < GetRowCount(); ++i)
    {
        SscSetting            setting = m_rowSettings[static_cast<size_t> (i)];
        std::vector<wstring>  items   = SscSettingsModel::GetChoices (setting);
        int                   choice  = SscSettingsModel::GetChoiceIndex (setting, switches);

        if (choice == SscSettingsModel::kCustom)
        {
            items.push_back (L"Custom");
            choice = static_cast<int> (items.size()) - 1;
        }

        m_rowCombos[i].SetItems    (items);
        m_rowCombos[i].SetSelected (choice);
        m_rowToggles[i].SetChecked (choice == 1);
        m_rowNoteText[i] = SscSettingsModel::GetNote (setting, switches);

        for (size_t at = m_rowNoteText[i].find (L"#2"); at != std::wstring::npos; at = m_rowNoteText[i].find (L"#2", at + 1))
        {
            m_rowNoteText[i][at + 1] = (wchar_t) (L'0' + m_slot);
        }
    }

    for (int i = GetRowCount(); i < kMaxRows; ++i)
    {
        m_rowNoteText[i].clear();
    }

    SyncSwitches (switches);

    m_attachment.SetMachineName   (SerialAttachmentView::GetMachineTitle (m_state));
    m_attachment.SetCassoLinkPort ((uint16_t) (SerialAttachmentView::kCassoLinkBasePort + m_slot));
    m_attachment.SyncChoice       ((m_state != nullptr) ? m_state->GetSerialAttachment (SerialPortId::Card, m_slot) : SerialAttachmentChoice {});
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::SetSlot
//
//  The note about one slot's connector, and an edit to it that has an error,
//  don't apply to another slot's card.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::SetSlot (int slot)
{
    if (slot != m_slot)
    {
        m_attachment.SetEmptyNote ({});
        m_attachment.SetChoice    ({});
    }

    m_slot = slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::OnRowPicked
//
//  A choice writes its switches into the staged entry. A mode change alters
//  the settings offered, so the rows are synced and laid out again.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::OnRowPicked (int row, int choice)
{
    SscSwitches  updated = ReadStagedSwitches();
    SscSetting   setting = SscSetting::Mode;
    bool         inRange = row >= 0 && row < GetRowCount();



    if (inRange)
    {
        setting = m_rowSettings[static_cast<size_t> (row)];

        SscSettingsModel::ApplyChoice (setting, choice, updated);
        StageSwitches (updated);

        if (setting == SscSetting::Mode)
        {
            Rebuild();
            Relayout();
        }

        MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::OnAttachmentChanged
//
//  The ImageWriter II sets the card to printer mode, and another device in
//  its place restores the earlier mode, so the settings are synced when the
//  switches changed.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::OnAttachmentChanged (const SerialAttachmentChoice & choice)
{
    HRESULT      hr     = S_OK;
    SscSwitches  before = ReadStagedSwitches();



    m_attachment.SetEmptyNote ({});

    if (m_state != nullptr)
    {
        hr = m_state->SetSerialAttachment (SerialPortId::Card, choice, m_slot);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (ReadStagedSwitches() != before)
    {
        Rebuild();
    }

    Relayout();
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::OnSwitchToggled
//
//  A switch flipped on the drawing is staged like a choice, and the settings
//  are synced to it; a flipped mode switch changes the settings offered.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::OnSwitchToggled (SscBank bank, int number)
{
    SscSwitches  updated = ReadStagedSwitches();



    updated.SetOn (bank, number, !updated.IsOn (bank, number));
    StageSwitches (updated);
    Rebuild();
    Relayout();
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::OnRestoreDefaults
//
//  The switches as the card ships and nothing on the connector, staged like
//  any other change.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::OnRestoreDefaults()
{
    HRESULT  hr = S_OK;



    StageSwitches (SscSwitches::MakeDefault());

    if (m_state != nullptr)
    {
        hr = m_state->SetSerialAttachment (SerialPortId::Card, {}, m_slot);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_attachment.SetEmptyNote ({});
    m_attachment.SetChoice    ({});

    Rebuild();
    Relayout();
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::ReadStagedSwitches
//
//  The staged entry's switches, or the card's default for a bank the entry
//  does not list or that does not parse.
//
////////////////////////////////////////////////////////////////////////////////

SscSwitches SerialCardPage::ReadStagedSwitches() const
{
    SscSwitches  switches = SscSwitches::MakeDefault();
    int          index    = (m_state != nullptr) ? m_state->FindSerialCard (m_slot) : -1;
    bool         parsed   = false;



    if (index >= 0)
    {
        const HardwareEntry &  entry = m_state->GetHardware()[static_cast<size_t> (index)];

        parsed = switches.TryParseBankText (SscBank::Sw1, entry.switchesSw1);
        IGNORE_RETURN_VALUE (parsed, false);
        parsed = switches.TryParseBankText (SscBank::Sw2, entry.switchesSw2);
        IGNORE_RETURN_VALUE (parsed, false);
    }

    return switches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::StageSwitches
//
//  A mode other than printer mode empties a connector that has the
//  ImageWriter II, and the reason is in the connector's note.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::StageSwitches (const SscSwitches & switches)
{
    HRESULT  hr         = S_OK;
    bool     hadPrinter = false;
    bool     hasPrinter = false;



    if (m_state != nullptr)
    {
        hadPrinter = m_state->GetSerialAttachment (SerialPortId::Card, m_slot).device == kpszImageWriterDevice;

        hr = m_state->SetSerialCardSwitches (m_slot,
                                             switches.GetBankText (SscBank::Sw1),
                                             switches.GetBankText (SscBank::Sw2));
        IGNORE_RETURN_VALUE (hr, S_OK);

        hasPrinter = m_state->GetSerialAttachment (SerialPortId::Card, m_slot).device == kpszImageWriterDevice;
    }

    if (hadPrinter && !hasPrinter)
    {
        m_attachment.SetEmptyNote (L"The ImageWriter II was disconnected because it requires printer mode.");
        m_attachment.SetChoice    (m_state->GetSerialAttachment (SerialPortId::Card, m_slot));
    }

    SyncSwitches (switches);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::SyncSwitches
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::SyncSwitches (const SscSwitches & switches)
{
    m_switchesView.SetSwitches (switches);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::SyncListenProblem
//
//  Called each dialog tick; the page is laid out again only when the
//  sentence changes.
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::SyncListenProblem()
{
    std::wstring  text    = m_listenProblem ? m_listenProblem() : std::wstring();
    bool          changed = text != m_listenBanner.GetText() || text.empty() == m_listenBanner.IsVisible();



    if (changed)
    {
        m_listenBanner.SetText    (text);
        m_listenBanner.SetVisible (!text.empty());

        Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerialCardPage::Relayout
//
////////////////////////////////////////////////////////////////////////////////

void SerialCardPage::Relayout()
{
    if (m_hasLayout)
    {
        Layout (m_lastRect, m_lastScaler);
    }

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}
