#pragma once

#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "Core/MachineConfig.h"



class DxuiHwndSource;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterLinkTarget
//
//  Where a Printing tab line opens: the Ports tab and a row, or the Slots
//  tab and a slot.
//
////////////////////////////////////////////////////////////////////////////////

struct PrinterLinkTarget
{
    bool  isPortsTab = false;
    int   row        = 0;      // a Ports row, or a slot number

    bool  operator== (const PrinterLinkTarget &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage
//
//  Machine configuration > Printing (FR-011): the host print-service preferences, shared by
//  every emulated machine (host print services are host resources, like the
//  keyboard). Edits write straight into GlobalUserPrefs; the sheet's apply
//  controller persists them on OK and reverts them on Cancel. None have a live
//  effect -- they bind at the next delivery.
//
//  The lines at the top are links, one for each of the staged machine's
//  connectors that has the ImageWriter II, or one to the tab where it is
//  attached. A click, Enter, or Space on a line opens that connector's tab
//  and row. The printer is attached on the Slots and Ports tabs.
//
//      * Resolution     (DxuiComboBox: 288 / 576 dpi, FR-028)
//      * Dot style      (DxuiComboBox: ink / plain, FR-027)
//
//  Plus the ImageWriter II mechanical-sound knobs (FR-034), which likewise
//  write straight into GlobalUserPrefs and bind when the printer next sounds.
//  A master toggle (on by default) enables the whole group; its children
//  disable + dim when it is off:
//
//      * Printer sound  (DxuiToggle: master enable) + its children:
//          - Volume     (DxuiSlider: 0..100 %)
//          - Manual pan (DxuiCheckbox: pin the stereo pan) + its child:
//              - Pan    (DxuiSlider: Left .. Center .. Right)
//
//  A "Restore defaults" button (matching DiskPage's) puts every control on the
//  page back to the GlobalUserPrefs field defaults; Cancel still reverts it
//  like any other edit, OK persists it.
//
//  The delivery destination is no longer a preference: the preview's Print /
//  Save buttons (and the File menu's Copy) choose it per action, and Save
//  always prompts for the PNG path, so a stored destination + folder are gone.
//
////////////////////////////////////////////////////////////////////////////////

class PrintingPage : public DxuiPropertyPage
{
public:
    explicit PrintingPage (std::wstring title = L"Printing");

    // Backing store; seeds the controls and wires their change callbacks.
    void  SetPrefs             (GlobalUserPrefs * prefs);

    static constexpr size_t  kMaxLinks = 9;      // seven slots and two ports

    using OpenFn = std::function<void (const PrinterConnection & connection)>;

    // The staged machine, whose printer connectors the lines list.
    void  SetState             (SettingsPanelState * state);

    // Called with a line's connector when the line is clicked or pressed;
    // with no connector for the line that is visible when no printer is
    // attached.
    void  SetOnOpen            (OpenFn fn) { m_onOpen = std::move (fn); }

    // Picks up a change made elsewhere in the sheet that attaches or
    // detaches the printer. Called each dialog tick; the lines change only
    // when the connectors differ.
    void  Sync                 ();

    void  SetPopupHost         (DxuiHwndSource * host);

    // Pure helpers: a connector's line, the lines for the staged
    // connectors, and where a line opens. Exposed for unit tests.
    static std::wstring               GetConnectionText (const PrinterConnection & connection, bool hasOnePort = false);
    static std::vector<std::wstring>  GetLineTexts      (const std::vector<PrinterConnection> & connections, bool hasSerialPorts, bool hasOnePort = false);
    static PrinterLinkTarget          GetLinkTarget     (const PrinterConnection & connection, const SettingsPanelState & state);

    void  Layout               (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Paint                (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    void  Rebuild              ();

    // Test / wiring accessors.
    size_t               GetLineCount           () const { return m_lineTexts.size(); }
    const std::wstring & GetLineText            (size_t line) const { return m_lineTexts[line]; }
    DxuiButton         & GetLine                (size_t line)       { return m_links[line]; }
    DxuiComboBox       & GetResolutionDropdown  ()       { return m_dpi;         }
    DxuiComboBox       & GetDotStyleDropdown    ()       { return m_dotStyle;     }
    const DxuiComboBox & GetResolutionDropdown  () const { return m_dpi;         }
    const DxuiComboBox & GetDotStyleDropdown    () const { return m_dotStyle;     }
    DxuiToggle         & GetSoundsToggle        ()       { return m_soundsToggle; }
    DxuiSlider         & GetVolumeSlider        ()       { return m_volume;       }
    DxuiCheckbox       & GetPanOverrideCheckbox ()       { return m_panOverride;  }
    DxuiSlider         & GetPanSlider           ()       { return m_pan;          }
    DxuiButton         & ResetButton            ()       { return m_reset;        }

private:
    static RECT  MakeRect        (int l, int t, int w, int h);
    static int   DotStyleToIndex (const std::string & token);

    void  ConfigureVolumeSlider (DxuiSlider & slider, const RECT & rect);
    void  ConfigurePanSlider    (DxuiSlider & slider, const RECT & rect);

    // Enable / dim the printer-sound children from the current prefs: the
    // volume + manual-pan controls follow the master toggle, and the pan
    // slider additionally follows the manual-pan checkbox.
    void  ApplyEnabledState     ();

    // Put every pref on the page back to the GlobalUserPrefs field defaults
    // and re-sync the widgets (explicitly -- NOT via Rebuild, which would
    // replace this button's own OnClick closure while it is executing).
    void  ResetToDefaults       ();

    void  SyncConnection        ();
    void  OnLine                (size_t line);

    GlobalUserPrefs *     m_prefs = nullptr;
    SettingsPanelState *  m_state = nullptr;
    OpenFn                m_onOpen;

    std::array<DxuiButton, kMaxLinks>  m_links;
    std::vector<std::wstring>          m_lineTexts;
    std::vector<PrinterConnection>     m_lineConnections;
    int                                m_lineMaxWidthPx = 0;

    // The last layout, for laying out again when the number of lines
    // changes.
    bool           m_hasLayout = false;
    RECT           m_lastRect  = {};
    DxuiDpiScaler  m_lastScaler;

    DxuiLabel     m_dpiLabel;
    DxuiComboBox  m_dpi;
    DxuiLabel     m_styleLabel;
    DxuiComboBox  m_dotStyle;

    DxuiLabel     m_audioLabel;
    DxuiToggle    m_soundsToggle;
    DxuiLabel     m_volumeLabel;
    DxuiSlider    m_volume;
    DxuiCheckbox  m_panOverride;
    DxuiLabel     m_panLabel;
    DxuiSlider    m_pan;

    DxuiButton    m_reset;
};
