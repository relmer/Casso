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
    Adopt (m_printerBanner);
    Adopt (m_connectionLabel);
    Adopt (m_connection);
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
    m_connection.SetPopupHost (host);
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
    m_choices.clear();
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
//  The list is replaced only when the connectors differ, so an open list is
//  not rebuilt under the pointer each tick. The selection and the banner
//  follow the staged connector, which the Machine tab or the Serial card
//  page may also have changed.
//
////////////////////////////////////////////////////////////////////////////////

void PrintingPage::SyncConnection()
{
    std::vector<PrinterConnection>  choices;
    std::vector<std::wstring>       labels;
    PrinterConnection               current;
    std::wstring                    banner;
    int                             selected = 0;



    if (m_state == nullptr)
    {
        return;
    }

    choices = m_state->GetPrinterChoices();
    current = m_state->GetPrinterConnection();

    if (choices != m_choices)
    {
        m_choices = choices;

        for (const PrinterConnection & choice : m_choices)
        {
            labels.push_back (GetConnectionLabel (choice));
        }

        m_connection.SetItems (labels);
        m_connection.SetSelect ([this] (int index)
        {
            std::wstring  notice;

            if (m_state != nullptr && index >= 0 && index < (int) m_choices.size())
            {
                m_state->SetPrinterConnection (m_choices[(size_t) index]);
                notice = m_state->TakeNotice();
                SyncConnection();
                MarkDirty();
            }

            if (!notice.empty() && m_onNotice)
            {
                m_onNotice (notice);
            }
        });
    }

    selected = (int) (std::find (m_choices.begin(), m_choices.end(), current) - m_choices.begin());

    if (selected >= (int) m_choices.size())
    {
        selected = 0;
    }

    if (m_connection.GetSelectedIndex() != selected)
    {
        m_connection.SetSelected (selected);
    }

    banner = GetBannerText (current, TextEncoding::NarrowToWide (m_state->GetMachineInfo().name));

    if (banner != m_bannerText)
    {
        m_bannerText = banner;
        m_printerBanner.SetText (banner);

        if (m_hasLayout)
        {
            Layout (m_lastRect, m_lastScaler);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::GetConnectionLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PrintingPage::GetConnectionLabel (const PrinterConnection & connection)
{
    std::wstring  label = L"Not connected";



    switch (connection.kind)
    {
        case PrinterConnection::Kind::ParallelCard:
            label = std::format (L"Parallel card in slot {}", connection.number);
            break;

        case PrinterConnection::Kind::SerialCard:
            label = std::format (L"Super Serial Card in slot {}", connection.number);
            break;

        case PrinterConnection::Kind::SerialPort:
            label = std::format (L"Serial port {}", connection.number);
            break;

        default:
            break;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::GetBannerText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PrintingPage::GetBannerText (const PrinterConnection & connection, const std::wstring & machineName)
{
    std::wstring  text;



    switch (connection.kind)
    {
        case PrinterConnection::Kind::ParallelCard:
            text = std::format (L"Emulating an Apple ImageWriter II on the parallel card in slot {}.", connection.number);
            break;

        case PrinterConnection::Kind::SerialCard:
            text = std::format (L"Emulating an Apple ImageWriter II on the Super Serial Card in slot {}.", connection.number);
            break;

        case PrinterConnection::Kind::SerialPort:
            text = std::format (L"Emulating an Apple ImageWriter II on serial port {}.", connection.number);
            break;

        default:
            text = machineName.empty() ? std::wstring (L"No printer is connected.")
                                       : L"No printer is connected to this " + machineName + L".";
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage::Layout
//
//  Lays out the Printing page: a status banner across the top, then the
//  labeled option rows below it.
//
//  The banner's height is MEASURED, not fixed, and the running y advances by
//  whatever it comes back as. Its message wraps, so a long one -- "no printer
//  card in this machine", say -- pushes every control below it down rather
//  than being clipped to a guessed height.
//
//  Which is why it comes first: reflow only works downward, so anything whose
//  height depends on content has to be laid out before what follows it.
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



    // Printer info banner across the top: as wide as the page minus the control
    // margin, its height driven by how far the message wraps -- so a long message
    // pushes every control below it down (reflow) instead of clipping.
    int    bannerWidth  = (rect.right - rect.left) - pad * 2;
    int    bannerHeight = (int) std::ceil (m_printerBanner.GetPreferredHeightPx ((float) bannerWidth, scaler));

    m_printerBanner.SetRect (MakeRect (x, y, bannerWidth, bannerHeight));
    m_printerBanner.Layout (m_printerBanner.GetBounds(), scaler);
    y += bannerHeight + sectionGap;

    // Its items follow the staged machine, so SyncConnection sets them.
    m_connectionLabel.SetRect (MakeRect (x, y, labelWidth, rowHeight));
    m_connectionLabel.SetText (L"Connected to:");
    m_connection.SetRect (MakeRect (controlsX, y, dropWidth, rowHeight));
    y += rowHeight + sectionGap;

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

    m_connectionLabel.Layout (m_connectionLabel.GetBounds(), scaler);
    m_connection.Layout (m_connection.GetBounds(), scaler);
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
