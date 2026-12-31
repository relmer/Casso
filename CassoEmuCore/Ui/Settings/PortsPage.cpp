#include "Pch.h"

#include "Ui/Settings/PortsPage.h"
#include "Ui/Settings/SettingsPanelState.h"





// Layout metrics (DIP). The panel's rows match the Super Serial Card's.
static constexpr int    s_kValueWidthDp    = 190;     // a row's text, cut short past this
static constexpr int    s_kLabelGapDp      = 12;      // after the panel's label column
static constexpr int    s_kControlsWidthDp = 400;
static constexpr int    s_kControlsMinDp   = 300;
static constexpr int    s_kSectionGapDp    = 14;
static constexpr int    s_kRowGapDp        = 8;
static constexpr int    s_kNoteHeightDp    = 36;      // a note that can't be measured
static constexpr float  s_kNoteFontDp      = 12.0f;   // the device's note





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::PortsPage
//
////////////////////////////////////////////////////////////////////////////////

PortsPage::PortsPage (std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    m_rows.SetRowCount (kRowCount);

    m_rowLabels[kPort1Row].SetText (L"Port 1 (Printer):");
    m_rowLabels[kPort2Row].SetText (L"Port 2 (Modem):");
    m_rowLabels[kDiskRow].SetText  (L"Disk port:");

    for (int row = 0; row < kRowCount; row++)
    {
        Adopt (m_rowLabels[(size_t) row]);
        Adopt (m_rowValues[(size_t) row]);

        m_rowValues[(size_t) row].SetOnFocus ([this, row] ()
        {
            if (row != m_selectedRow)
            {
                m_rows.SetNewlyFocusedRow (GetRowIndex (row));
                SelectRow (row);
            }
        });
        m_rowValues[(size_t) row].SetOnMove ([this, row] (int delta)
        {
            FocusRow (GetRowAt (std::clamp (GetRowIndex (row) + delta, 0, GetShownRowCount() - 1)));
        });

    }

    for (int row = 0; row < kSerialRowCount; row++)
    {
        GetView (row).AdoptInto          (m_portPanels[(size_t) row]);
        GetView (row).SetOnChange        ([this, row] (const SerialAttachmentChoice & choice) { OnChanged (row, choice); });
        GetView (row).SetOnLayoutChanged ([this] () { OnViewLayoutChanged(); });

        m_portPanels[(size_t) row].SetVisible (row == m_selectedRow);
        m_detailGroup.Adopt (m_portPanels[(size_t) row]);
    }

    // The //c firmware adds a line feed after a carriage return on port 1 and
    // not on port 2.
    m_port2.SetPrinterNote (L"Port 2 doesn't add a line feed after each line, so lines print over each other unless your software turns line feeds on.");

    m_diskPort.SetVisible  (m_selectedRow == kDiskRow);
    m_diskPort.SetOnChange ([this] () { OnDiskPortChanged(); });
    m_detailGroup.Adopt (m_diskPort);

    Adopt (m_detailGroup);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::SetState
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::SetState (SettingsPanelState * state)
{
    m_state = state;
    m_diskPort.SetState (state);
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::SetPopupHost
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::SetPopupHost (DxuiHwndSource * host)
{
    m_port1.SetPopupHost    (host);
    m_port2.SetPopupHost    (host);
    m_diskPort.SetPopupHost (host);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::SetSerialPorts
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::SetSerialPorts (IHostSerialPorts * ports)
{
    m_port1.SetSerialPorts (ports);
    m_port2.SetSerialPorts (ports);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::SetAdapters
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::SetAdapters (const SerialAttachmentView::AdaptersFn & fn)
{
    m_port1.SetAdapters (fn);
    m_port2.SetAdapters (fn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::SetOnBrowse
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::SetOnBrowse (SerialAttachmentView::BrowseFn fn)
{
    m_port1.SetOnBrowse (fn);
    m_port2.SetOnBrowse (std::move (fn));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::Rebuild
//
//  Each port's device from the staged machine, and its row's text. Port 1
//  offers TCP port 6501 for CassoLink, and port 2, 6502. The disk port's
//  row is the drives on it. On a machine with one serial port, port 2's row
//  is hidden.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::Rebuild()
{
    SerialAttachmentChoice  none;
    int                     row = 0;



    m_hasOnePort = m_state != nullptr && m_state->GetSerialPortCount() == 1;

    m_rows.SetRowCount (GetShownRowCount());
    m_rowLabels[kPort1Row].SetText (m_hasOnePort ? L"Serial port:" : L"Port 1 (Printer):");

    for (row = 0; row < kRowCount; row++)
    {
        m_rowLabels[(size_t) row].SetVisible (IsRowShown (row));
        m_rowValues[(size_t) row].SetVisible (IsRowShown (row));
    }

    // The selected row's options are hidden with the row.
    m_selectedRow = GetShownRow (m_selectedRow);

    for (row = 0; row < kSerialRowCount; row++)
    {
        SerialAttachmentView  & view = GetView (row);

        view.SetMachineName   (SerialAttachmentView::GetMachineTitle (m_state));
        view.SetCassoLinkPort ((uint16_t) (SerialPortDevice::kCassoLinkBasePort + 1 + row));
        view.SyncChoice       ((m_state != nullptr) ? m_state->GetSerialAttachment (GetRowPort (row)) : none);

        m_rowValues[(size_t) row].SetText (view.GetSummary());
    }

    m_diskPort.Rebuild();
    m_rowValues[kDiskRow].SetText (m_diskPort.GetSummary());

    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    m_hasLayout = true;
    m_baseRect  = rect;
    m_scaler    = scaler;

    m_rows.SetPlace (rect, scaler);
    MeasureColumns();
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::MeasureColumns
//
//  The list is as wide as its widest label and a fixed width of text, so
//  its width is the same whatever is on each connector.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::MeasureColumns()
{
    const DxuiDpiScaler  & s       = m_scaler;
    int                    labelPx = 0;



    for (const DxuiLabel & label : m_rowLabels)
    {
        labelPx = std::max (labelPx, m_rows.MeasureTextPx (label.GetText()));
    }

    labelPx += s.ToPx (DxuiComboBox::kTextInsetDip);

    m_rows.SetColumnsPx (labelPx, labelPx + s.ToPx (SettingsRowPanel::kLabelGapDp) + s.ToPx (s_kValueWidthDp) + 2 * s.ToPx (SettingsRowPanel::kRowInsetDp));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::GetDetailLabelColumnPx
//
//  The panel's label column: the widest label of any device's options, and
//  the gap before the controls.
//
////////////////////////////////////////////////////////////////////////////////

int PortsPage::GetDetailLabelColumnPx() const
{
    int  widest = 0;



    for (const std::wstring & label : m_port1.GetRowLabels())
    {
        widest = std::max (widest, m_rows.MeasureTextPx (label));
    }

    return widest + m_scaler.ToPx (s_kLabelGapDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::GetNoteHeightPx
//
//  The height of a device's note wrapped to `widthPx`, or two lines when it
//  can't be measured.
//
////////////////////////////////////////////////////////////////////////////////

int PortsPage::GetNoteHeightPx (const std::wstring & note, int widthPx) const
{
    HRESULT  hr      = S_OK;
    float    noteDip = 0.0f;
    int      noteH   = m_scaler.ToPx (s_kNoteHeightDp);



    if (note.empty() || widthPx <= 0)
    {
        return noteH;
    }

    hr = DxuiTextRenderer::MeasureWrappedDip (note.c_str(), s_kNoteFontDp, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal,
                                              (float) widthPx * (float) DxuiDpiScaler::kBaseDpi / (float) m_scaler.GetDpi(), noteDip);

    if (SUCCEEDED (hr) && noteDip > 0.0f)
    {
        noteH = (int) std::ceil (m_scaler.ToPxf (noteDip));
    }

    return noteH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::Relayout
//
//  The rows at the left and the selected row's device and options in the
//  panel at the right. The panel is as tall as the tallest device's options,
//  so it is one size whichever device is chosen.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::Relayout()
{
    const DxuiDpiScaler            & s             = m_scaler;
    const RECT                     & rect          = m_baseRect;
    int                              pad           = s.ToPx (SettingsRowPanel::kPagePadDp);
    int                              rowH          = s.ToPx (SettingsRowPanel::kRowHeightDp);
    int                              labelW        = GetDetailLabelColumnPx();
    int                              x             = m_rows.GetDetailLeftPx();
    int                              right         = rect.right - pad;
    int                              top           = rect.top + pad;
    int                              controlsWidth = std::max (0, std::min (s.ToPx (s_kControlsWidthDp), right - x - labelW));
    int                              bottom        = top;
    int                              largest       = 0;
    int                              row           = 0;
    int                              diskBottom    = 0;
    SerialAttachmentView::Metrics    metrics       = { rowH, s.ToPx (s_kRowGapDp), s.ToPx (s_kSectionGapDp), s.ToPx (s_kNoteHeightDp) };
    std::function<int (const std::wstring &)>  noteHeightPx = [this, &controlsWidth] (const std::wstring & note) { return GetNoteHeightPx (note, controlsWidth); };



    if (!m_hasLayout || rect.right <= rect.left)
    {
        return;
    }

    for (row = 0; row < kRowCount; row++)
    {
        m_rowLabels[(size_t) row].Layout  (m_rowLabels[(size_t) row].GetBounds(), s);
        m_rowLabels[(size_t) row].SetRect (m_rows.GetRowLabelRect (GetRowIndex (row)));
        m_rowValues[(size_t) row].Layout  (m_rows.GetRowValueRect (GetRowIndex (row)), s);
    }

    for (row = 0; row < kSerialRowCount; row++)
    {
        SerialAttachmentView  & view       = GetView (row);
        int                     viewBottom = 0;



        // The note wraps to the controls' width, so it is as tall as its lines.
        metrics.noteHeight = GetNoteHeightPx (view.GetNote(), controlsWidth);
        viewBottom         = view.Layout (x, top, labelW, controlsWidth, metrics, s);

        m_portPanels[(size_t) row].SetVisible (row == m_selectedRow);

        largest = std::max (largest, view.GetLargestHeightPx (metrics, noteHeightPx));
        bottom  = (row == m_selectedRow) ? viewBottom : bottom;
    }

    // The disk port's chain editor, in the same column as the ports' options.
    m_diskPort.SetLabelColumnPx (labelW);
    diskBottom = m_diskPort.Place (x, top, labelW + controlsWidth, s);
    largest    = std::max (largest, m_diskPort.GetLargestHeightPx (labelW + controlsWidth, s));
    bottom     = (m_selectedRow == kDiskRow) ? diskBottom : bottom;
    m_diskPort.SetVisible (m_selectedRow == kDiskRow);

    bottom = std::max ({ top + largest, m_rows.GetListBottomPx(), bottom }) + pad / 2;

    // The surface the selected row's controls are on, which the selected row
    // in the list joins.
    m_panelRect = { x - pad, top - pad / 2, right + pad, bottom };

    for (DxuiPanel & panel : m_portPanels)
    {
        panel.SetBounds (m_panelRect);
    }

    m_diskPort.SetBounds (m_panelRect);

    // Tab goes to the selected row's options right after the row: their group
    // sorts level with the row's text and before the next row.
    m_detailGroup.SetBounds (m_panelRect);
    m_detailGroup.SetPlace  ({ x, m_rows.GetRowValueRect (GetRowIndex (m_selectedRow)).top, x + labelW + controlsWidth, m_rows.GetRowValueRect (GetRowIndex (m_selectedRow)).top + rowH });

    DxuiPanel::SetBounds (rect);
    SetContentHeightPx   (bottom + pad - rect.top);
    SetMinContentWidthPx (pad + m_rows.GetListWidthPx() + s.ToPx (SettingsRowPanel::kPanelGapDp) + labelW + s.ToPx (s_kControlsMinDp) + pad);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::Paint
//
//  The controls, then the outline around the selected row's controls and
//  its row in the list.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiPanel::Paint (painter, text, theme);

    m_rows.PaintOutline (painter, theme, GetRowIndex (m_selectedRow), m_panelRect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::OnMouse
//
//  A press that selects a row moves the focus to that row's text. Any other
//  event goes to the controls.
//
////////////////////////////////////////////////////////////////////////////////

bool PortsPage::OnMouse (const DxuiMouseEvent & ev)
{
    int   index   = m_rows.GetPressedRow (ev, GetRowIndex (m_selectedRow));
    bool  handled = index >= 0;



    if (handled)
    {
        FocusRow (GetRowAt (index));
    }
    else
    {
        handled = DxuiPropertyPage::OnMouse (ev);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::GetShownRow
//
//  The row itself, or the first row in place of one the machine lacks.
//
////////////////////////////////////////////////////////////////////////////////

int PortsPage::GetShownRow (int row) const
{
    row = std::clamp (row, 0, kRowCount - 1);

    return IsRowShown (row) ? row : kPort1Row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::SelectRow
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::SelectRow (int row)
{
    row = GetShownRow (row);

    if (row == m_selectedRow)
    {
        return;
    }

    m_selectedRow = row;
    Relayout();

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::FocusRow
//
//  Selects a row and moves the focus to its text.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::FocusRow (int row)
{
    int  other = 0;



    row = GetShownRow (row);
    SelectRow (row);

    // Only the row moved to has the look of having the focus.
    for (other = 0; other < kRowCount; other++)
    {
        if (other != row)
        {
            m_rowValues[(size_t) other].SetFocused (false);
        }
    }

    if (m_onFocusRequest)
    {
        m_onFocusRequest (&m_rowValues[(size_t) row]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::FocusError
//
//  Selects the first row with an error and moves the focus to the control to
//  correct.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::FocusError()
{
    int  row = m_port1.IsErrorShown() ? kPort1Row : kPort2Row;



    if (!HasError())
    {
        return;
    }

    FocusRow (row);

    if (m_onFocusRequest)
    {
        m_onFocusRequest (GetView (row).GetErrorControl());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::OnChanged
//
//  Stages a row's device, and sets the row's text to it.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::OnChanged (int row, const SerialAttachmentChoice & choice)
{
    HRESULT  hr = S_OK;



    if (m_state != nullptr)
    {
        hr = m_state->SetSerialAttachment (GetRowPort (row), choice);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_rowValues[(size_t) row].SetText (GetView (row).GetSummary());

    Relayout();
    MarkDirty();

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::OnViewLayoutChanged
//
//  A row or an error came or went without a change to the staged device.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::OnViewLayoutChanged()
{
    Relayout();

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage::OnDiskPortChanged
//
//  Sets the disk port row's text to the drives on the port.
//
////////////////////////////////////////////////////////////////////////////////

void PortsPage::OnDiskPortChanged()
{
    m_rowValues[kDiskRow].SetText (m_diskPort.GetSummary());

    Relayout();
    MarkDirty();

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}
