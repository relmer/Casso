#include "Pch.h"

#include "PrintingPage.h"
#include "SettingsPanelState.h"
#include "Core/TextEncoding.h"




// Layout metrics (DIP).
static constexpr int    s_kRowHeightDp     = 28;
static constexpr int    s_kLabelWidthDp    = 130;
static constexpr int    s_kDropdownWidthDp = 220;
static constexpr int    s_kCheckWidthDp    = 140;
static constexpr int    s_kResetWidthDp    = 130;   // matches DiskPage's restore button
static constexpr int    s_kChildIndentDp   = 18;    // one nesting step (matches DxuiTreeView)
static constexpr int    s_kSectionGapDp    = 14;
static constexpr int    s_kPagePadDp       = 16;
static constexpr float  s_kLinkFontDp      = 13.0f;   // a link's text, for measuring its width





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT PrintingPage::MakeRect (int l, int t, int w, int h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::DotStyleToIndex
//
//  Dot-style token -> dropdown index (index 1 == "plain", else 0 == "ink").
//
////////////////////////////////////////////////////////////////////////////////

int PrintingPage::DotStyleToIndex (const std::string & token)
{
    return token == "plain" ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::PrintingPage
//
//  Registers each member widget in the page's child tree (non-owning Adopt),
//  like DiskPage; Layout positions them and Rebuild wires their callbacks.
//
////////////////////////////////////////////////////////////////////////////////

PrintingPage::PrintingPage (std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    for (size_t line = 0; line < kMaxLinks; line++)
    {
        m_links[line].SetVariant (DxuiButton::Variant::Link);
        m_links[line].SetVisible (false);
        m_links[line].SetOnClick ([this, line] () { OnLine (line); });
        Adopt (m_links[line]);
    }

    Adopt (m_dpiLabel);
    Adopt (m_dpi);
    Adopt (m_styleLabel);
    Adopt (m_dotStyle);
    Adopt (m_audioLabel);
    Adopt (m_soundsToggle);
    Adopt (m_volumeLabel);
    Adopt (m_volume);
    Adopt (m_panOverride);
    Adopt (m_panLabel);
    Adopt (m_pan);
    Adopt (m_reset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::SetPrefs
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::SetPrefs (GlobalUserPrefs * prefs)
{
    m_prefs = prefs;
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::SetPopupHost
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::SetPopupHost (DxuiHwndSource * host)
{
    m_dpi.SetPopupHost      (host);
    m_dotStyle.SetPopupHost (host);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::SetState
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::SetState (SettingsPanelState * state)
{
    m_state = state;
    SyncConnection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::Sync
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::Sync()
{
    SyncConnection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::SyncConnection
//
//  The lines follow the staged connectors, which the Slots and Ports tabs
//  change.
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::SyncConnection()
{
    std::vector<PrinterConnection>  connections;
    std::vector<std::wstring>       texts;
    size_t                          line = 0;



    if (m_state == nullptr)
    {
        return;
    }

    connections = m_state->GetPrinterConnections();
    texts       = GetLineTexts (connections, m_state->HasBuiltInSerialPorts(), m_state->GetSerialPortCount() == 1);

    if (texts == m_lineTexts && connections == m_lineConnections)
    {
        return;
    }

    m_lineTexts       = texts;
    m_lineConnections = connections;

    for (line = 0; line < kMaxLinks; line++)
    {
        m_links[line].SetLabel   ((line < texts.size()) ? texts[line] : std::wstring());
        m_links[line].SetVisible (line < texts.size());
    }

    if (m_hasLayout)
    {
        Layout (m_lastRect, m_lastScaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::OnLine
//
//  A line's connector, or no connector for the line that is visible when
//  no printer is attached.
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::OnLine (size_t line)
{
    PrinterConnection  connection;



    if (line < m_lineConnections.size())
    {
        connection = m_lineConnections[line];
    }

    if (m_onOpen)
    {
        m_onOpen (connection);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::GetConnectionText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PrintingPage::GetConnectionText (const PrinterConnection & connection, bool hasOnePort)
{
    std::wstring  text;



    switch (connection.kind)
    {
        case PrinterConnection::Kind::ParallelCard:
            text = std::format (L"ImageWriter II on the parallel card in slot {}", connection.number);
            break;

        case PrinterConnection::Kind::SerialCard:
            text = std::format (L"ImageWriter II on the Super Serial Card in slot {}", connection.number);
            break;

        case PrinterConnection::Kind::SerialPort:
            text = hasOnePort ? std::wstring (L"ImageWriter II on the serial port") : std::format (L"ImageWriter II on Port {}", connection.number);
            break;

        default:
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::GetLineTexts
//
//  A line for each connector with the printer. With none, the tab on which
//  one is attached: Ports on a machine with built-in serial ports, or Slots.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> PrintingPage::GetLineTexts (const std::vector<PrinterConnection> & connections, bool hasSerialPorts, bool hasOnePort)
{
    std::vector<std::wstring>  texts;



    for (const PrinterConnection & connection : connections)
    {
        if (texts.size() < kMaxLinks)
        {
            texts.push_back (GetConnectionText (connection, hasOnePort));
        }
    }

    if (texts.empty())
    {
        texts.push_back (hasSerialPorts ? L"No printer is attached. Attach one on the Ports tab."
                                        : L"No printer is attached. Attach one on the Slots tab.");
    }

    return texts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::GetLinkTarget
//
//  A port's row on the Ports tab, or a card's slot on the Slots tab. With
//  no connector, Port 1 on a machine with built-in serial ports; otherwise
//  the first turned-on parallel card or Super Serial Card, or slot 1.
//
////////////////////////////////////////////////////////////////////////////////

PrinterLinkTarget PrintingPage::GetLinkTarget (const PrinterConnection & connection, const SettingsPanelState & state)
{
    constexpr int      kFirstSlot = 1;
    PrinterLinkTarget  target     = { false, kFirstSlot };
    int                found      = 0;



    switch (connection.kind)
    {
        case PrinterConnection::Kind::SerialPort:
            target = { true, connection.number - 1 };
            break;

        case PrinterConnection::Kind::ParallelCard:
        case PrinterConnection::Kind::SerialCard:
            target = { false, connection.number };
            break;

        default:
            if (state.HasBuiltInSerialPorts())
            {
                target = { true, 0 };
                break;
            }

            for (const HardwareEntry & entry : state.GetHardware())
            {
                bool  isPrinterCard = entry.type == kpszParallelPrinterDevice || entry.type == kpszSuperSerialCardDevice;

                if (found == 0 && entry.kind == HardwareEntryKind::Slot && entry.enabled && isPrinterCard)
                {
                    found = entry.slot;
                }
            }

            target = { false, (found != 0) ? found : kFirstSlot };
            break;
    }

    return target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::Layout
//
//  Lays out the Printing page: a line for each printer connector across the
//  top, then the labeled option rows below them.
//
//  Every control shares one x column so the page reads as an aligned form,
//  matching the other settings pages.
//
//  Dropdown items are set here beside the geometry, since the widest item and
//  the dropdown's width are the same design decision.
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::Layout (const RECT & rect, const DxuiDpiScaler & scaler)
{
    int  pad         = scaler.ToPx (s_kPagePadDp);
    int  rowHeight   = scaler.ToPx (s_kRowHeightDp);
    int  labelWidth  = scaler.ToPx (s_kLabelWidthDp);
    int  dropWidth   = scaler.ToPx (s_kDropdownWidthDp);
    int  checkWidth  = scaler.ToPx (s_kCheckWidthDp);
    int  resetWidth  = scaler.ToPx (s_kResetWidthDp);
    int  childIndent = scaler.ToPx (s_kChildIndentDp);
    int  sectionGap  = scaler.ToPx (s_kSectionGapDp);
    int  x           = rect.left + pad;
    int  y           = rect.top  + pad;
    int  controlsX   = x + labelWidth;



    // A line for each connector, as wide as the page until Paint fits it to
    // its text.
    m_lineMaxWidthPx = std::max (0, (int) (rect.right - rect.left) - pad * 2);

    for (size_t line = 0; line < kMaxLinks; line++)
    {
        m_links[line].Layout (MakeRect (x, y, m_lineMaxWidthPx, rowHeight), scaler);
        y += (line < m_lineTexts.size()) ? rowHeight : 0;
    }

    y += sectionGap;

    m_dpiLabel.SetRect  (MakeRect (x, y, labelWidth, rowHeight));
    m_dpiLabel.SetText  (L"Output resolution:");
    m_dpi.SetRect  (MakeRect (controlsX, y, dropWidth, rowHeight));
    m_dpi.SetItems ({ L"288 dpi (draft)", L"576 dpi (high)" });
    y += rowHeight + sectionGap;

    m_styleLabel.SetRect  (MakeRect (x, y, labelWidth, rowHeight));
    m_styleLabel.SetText  (L"Dot style:");
    m_dotStyle.SetRect  (MakeRect (controlsX, y, dropWidth, rowHeight));
    m_dotStyle.SetItems ({ L"Ink (round dots)", L"Plain (square)" });
    y += rowHeight + sectionGap;

    // Printer sound: a master toggle whose children (volume, manual pan) indent
    // one step; the pan slider indents a second step under the manual-pan
    // checkbox. Labels indent; the controls stay in one column.
    m_audioLabel.SetRect (MakeRect (x, y, labelWidth, rowHeight));
    m_audioLabel.SetText (L"Printer sound:");
    m_soundsToggle.SetRect (MakeRect (controlsX, y, checkWidth, rowHeight));
    y += rowHeight + sectionGap;

    m_volumeLabel.SetRect (MakeRect (x + childIndent, y, labelWidth - childIndent, rowHeight));
    m_volumeLabel.SetText (L"Volume:");
    ConfigureVolumeSlider (m_volume, MakeRect (controlsX, y, dropWidth, rowHeight));
    y += rowHeight + sectionGap;

    m_panOverride.SetRect  (MakeRect (x + childIndent, y, labelWidth + dropWidth - childIndent, rowHeight));
    m_panOverride.SetLabel (L"Manual stereo pan");
    y += rowHeight + sectionGap;

    m_panLabel.SetRect (MakeRect (x + childIndent * 2, y, labelWidth - childIndent * 2, rowHeight));
    m_panLabel.SetText (L"Pan:");
    ConfigurePanSlider (m_pan, MakeRect (controlsX, y, dropWidth, rowHeight));
    y += rowHeight + sectionGap;

    m_reset.SetLabel (L"Restore defaults");
    m_reset.Layout   (MakeRect (controlsX, y, resetWidth, rowHeight));
    y += rowHeight + sectionGap;

    m_dpiLabel.Layout (m_dpiLabel.GetBounds(), scaler);
    m_dpi.Layout (m_dpi.GetBounds(), scaler);
    m_styleLabel.Layout (m_styleLabel.GetBounds(), scaler);
    m_dotStyle.Layout (m_dotStyle.GetBounds(), scaler);
    m_audioLabel.Layout (m_audioLabel.GetBounds(), scaler);
    m_soundsToggle.Layout (m_soundsToggle.GetBounds(), scaler);
    m_volumeLabel.Layout (m_volumeLabel.GetBounds(), scaler);
    m_volume.Layout (m_volume.GetBounds(), scaler);
    m_panOverride.Layout (m_panOverride.GetBounds(), scaler);
    m_panLabel.Layout (m_panLabel.GetBounds(), scaler);
    m_pan.Layout (m_pan.GetBounds(), scaler);
    m_reset.Layout (m_reset.GetBounds(), scaler);

    DxuiPanel::SetBounds (rect);

    m_hasLayout  = true;
    m_lastRect   = rect;
    m_lastScaler = scaler;

    // Every control here is a fixed height, so the lowest one is where the
    // content ends, whatever the rect.
    SetContentHeightPx (GetLowestChildBottomPx() + scaler.ToPx (s_kPagePadDp) - rect.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::Paint
//
//  Each line is fitted to its text before it is drawn, so only the text is
//  the target of a click. A text renderer to measure with is first
//  available when the page is painted.
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT  hr       = S_OK;
    float    fontPx   = m_lastScaler.ToPxf (s_kLinkFontDp);
    size_t   line     = 0;



    for (line = 0; m_hasLayout && line < m_lineTexts.size(); line++)
    {
        RECT   bounds   = m_links[line].GetBounds();
        float  widthPx  = 0.0f;
        float  heightPx = 0.0f;

        hr = text.MeasureString (m_lineTexts[line].c_str(), fontPx, DxuiTheme::GetUiFace(), widthPx, heightPx);
        IGNORE_RETURN_VALUE (hr, S_OK);

        // With a failed or empty measurement, the line is the full width and
        // can be clicked anywhere.
        bounds.right = bounds.left + ((widthPx > 0.0f) ? std::min ((int) std::ceil (widthPx), m_lineMaxWidthPx) : m_lineMaxWidthPx);
        m_links[line].Layout (bounds, m_lastScaler);
    }

    DxuiPanel::Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::Rebuild
//
//  Syncs widgets to GlobalUserPrefs and wires each change back into it. Edits
//  have no live effect; the apply controller persists / reverts them.
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::Rebuild()
{
    GlobalUserPrefs *  prefs = m_prefs;



    if (prefs == nullptr)
    {
        return;
    }

    m_dpi.SetSelected      (prefs->printOutputDpi == 576 ? 1 : 0);
    m_dotStyle.SetSelected (DotStyleToIndex (prefs->printDotStyle));
    m_soundsToggle.SetChecked (prefs->printerAudioEnabled);
    m_volume.SetValue      (prefs->printerAudioVolume * 100.0f);
    m_panOverride.SetChecked (prefs->printerAudioPanOverride);
    m_pan.SetValue         (prefs->printerAudioPan * 100.0f);
    ApplyEnabledState      ();

    m_dpi.SetSelect ([this, prefs] (int idx)
    {
        prefs->printOutputDpi = (idx == 1) ? 576 : 288;
        MarkDirty();
    });

    m_dotStyle.SetSelect ([this, prefs] (int idx)
    {
        prefs->printDotStyle = (idx == 1) ? "plain" : "ink";
        MarkDirty();
    });

    m_soundsToggle.SetOnChange ([this, prefs] (bool checked)
    {
        prefs->printerAudioEnabled = checked;
        ApplyEnabledState();
        MarkDirty();
    });

    m_volume.SetOnChange ([this, prefs] (float v)
    {
        prefs->printerAudioVolume = v / 100.0f;
        MarkDirty();
    });

    m_panOverride.SetOnChange ([this, prefs] (bool checked)
    {
        prefs->printerAudioPanOverride = checked;
        ApplyEnabledState();
        MarkDirty();
    });

    m_pan.SetOnChange ([this, prefs] (float v)
    {
        prefs->printerAudioPan = v / 100.0f;
        MarkDirty();
    });

    m_reset.SetOnClick ([this] { ResetToDefaults(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::ResetToDefaults
//
//  Puts every pref on the page back to the GlobalUserPrefs field defaults (a
//  default-constructed instance IS the authority -- no duplicated constants to
//  drift) and re-syncs the widgets explicitly. Deliberately does NOT call
//  Rebuild: that would replace this button's own OnClick closure while it is
//  still executing. Cancel reverts the reset like any other edit; OK persists.
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::ResetToDefaults()
{
    GlobalUserPrefs   defaults;



    if (m_prefs == nullptr)
    {
        return;
    }

    m_prefs->printOutputDpi          = defaults.printOutputDpi;
    m_prefs->printDotStyle           = defaults.printDotStyle;
    m_prefs->printerAudioEnabled     = defaults.printerAudioEnabled;
    m_prefs->printerAudioVolume      = defaults.printerAudioVolume;
    m_prefs->printerAudioPanOverride = defaults.printerAudioPanOverride;
    m_prefs->printerAudioPan         = defaults.printerAudioPan;

    m_dpi.SetSelected         (m_prefs->printOutputDpi == 576 ? 1 : 0);
    m_dotStyle.SetSelected    (DotStyleToIndex (m_prefs->printDotStyle));
    m_soundsToggle.SetChecked (m_prefs->printerAudioEnabled);
    m_volume.SetValue         (m_prefs->printerAudioVolume * 100.0f);
    m_panOverride.SetChecked  (m_prefs->printerAudioPanOverride);
    m_pan.SetValue            (m_prefs->printerAudioPan * 100.0f);

    ApplyEnabledState();
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::ConfigureVolumeSlider
//
//  0-100% linear volume slider with a "%" readout (matches DiskPage).
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::ConfigureVolumeSlider (DxuiSlider & slider, const RECT & rect)
{
    constexpr float  s_kVolumeMax = 100.0f;



    slider.SetRect      (rect);
    slider.SetRange     (0.0f, s_kVolumeMax);
    slider.SetStep      (1.0f);
    slider.SetSuffix    (L"%");
    slider.SetDecimalPlaces (0);
    slider.SetShowTicks (true);
    slider.SetTickInterval (10.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::ConfigurePanSlider
//
//  Bipolar Left..Center..Right pan slider (matches DiskPage's pan sliders).
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::ConfigurePanSlider (DxuiSlider & slider, const RECT & rect)
{
    constexpr float  s_kPanMax = 100.0f;



    slider.SetRect      (rect);
    slider.SetRange     (-s_kPanMax, s_kPanMax);
    slider.SetStep      (5.0f);
    slider.SetShowTicks (true);
    slider.SetTickInterval (25.0f);
    slider.SetCenterOriginFill (true);
    slider.SetValueFormatter ([] (float v) -> std::wstring
    {
        std::wstring  result;
        int           pct = (int) std::lround (v);

        if (pct == 0)
        {
            result = L"Center";
        }
        else if (pct < 0)
        {
            result = std::to_wstring (-pct) + L"% L";
        }
        else
        {
            result = std::to_wstring (pct) + L"% R";
        }

        return result;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::ApplyEnabledState
//
//  Cascade the two nested gates: the master "Printer sound" toggle enables the
//  volume slider + manual-pan checkbox, and the pan slider is additionally
//  gated by the manual-pan checkbox (it auto-follows the preview when off).
//  Disabled controls dim their labels to match.
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::ApplyEnabledState()
{
    bool  soundsOn = (m_prefs != nullptr) && m_prefs->printerAudioEnabled;
    bool  panLive  = soundsOn && (m_prefs != nullptr) && m_prefs->printerAudioPanOverride;



    DxuiTextRole  childRole = soundsOn ? DxuiTextRole::Body : DxuiTextRole::Disabled;
    DxuiTextRole  panRole   = panLive  ? DxuiTextRole::Body : DxuiTextRole::Disabled;

    m_volume.SetEnabled      (soundsOn);
    m_panOverride.SetEnabled (soundsOn);
    m_pan.SetEnabled         (panLive);

    m_volumeLabel.SetTextRole (childRole);
    m_panLabel.SetTextRole    (panRole);
}
