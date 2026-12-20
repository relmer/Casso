#pragma once

#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "Core/MachineConfig.h"



class DxuiHwndSource;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  PrintingPage
//
//  Settings > Printing (FR-011): the host print-service preferences, shared by
//  every emulated machine (host print services are host resources, like the
//  keyboard). Edits write straight into GlobalUserPrefs; the sheet's apply
//  controller persists them on OK and reverts them on Cancel. None have a live
//  effect -- they bind at the next delivery.
//
//  The banner at the top lists the staged machine's connectors that have
//  the ImageWriter II. The printer is attached on the Slots and Ports tabs.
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

    // The staged machine, whose printer connectors the banner lists.
    void  SetState             (SettingsPanelState * state);

    // Picks up a change made elsewhere in the sheet that attaches or
    // detaches the printer. Called each dialog tick; the banner changes
    // only when the connectors differ.
    void  Sync                 ();

    void  SetPopupHost         (DxuiHwndSource * host);

    // Pure helpers: a connector's line in the banner, and the banner for
    // the staged connectors. Exposed for unit tests.
    static std::wstring  GetConnectionText (const PrinterConnection & connection);
    static std::wstring  GetBannerText     (const std::vector<PrinterConnection> & connections, bool hasSerialPorts);

    void  Layout               (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Rebuild              ();

    // Test / wiring accessors.
    const std::wstring & GetBannerTextShown     () const { return m_bannerText;   }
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

    GlobalUserPrefs *     m_prefs = nullptr;
    SettingsPanelState *  m_state = nullptr;

    DxuiInfoBar   m_printerBanner;
    std::wstring  m_bannerText;

    // The last layout, for laying out again when the banner's text changes
    // its height.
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
