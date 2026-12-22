#pragma once

#include "Pch.h"

#include "SettingsPanelState.h"



class IDxuiTheme;
class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPage
//
//  Settings page for the Disk ][ controller's per-drive user knobs and the
//  cassette tape settings, split out of MachinePage (GH #84). The tab exists
//  when the machine has a Disk ][ controller or a cassette port, and the
//  settings for the one it lacks are hidden:
//
//      * Write protect (one DxuiCheckbox per drive: D1 / D2)
//      * Write mode    (DxuiComboBox: buffer+flush / copy-on-write)
//      * Drive audio   (DxuiToggle: floppy sound on/off) + its children:
//          - Mechanism  (DxuiComboBox: shugart / alps)
//          - Motor / head / door volume sliders + audition play buttons
//          - Drive 1 / 2 pan sliders + audition play buttons
//          - Restore defaults
//
//  Change events route into the supplied SettingsPanelState through its
//  setter API; widgets read their initial state on Rebuild.
//
////////////////////////////////////////////////////////////////////////////////

class DiskPage : public DxuiPropertyPage
{
public:
    explicit DiskPage (std::wstring title = L"Disk");

    void  SetState              (SettingsPanelState * state);

    // Drive-audio preview hook. Invoked when a play button is clicked;
    // (drive 0/1, kind 0=motor 1=head 2=door, centered = play the test
    // sound panned to center so the volume is judged without bias).
    using TestSoundFn = std::function<void (int drive, int kind, bool centered)>;
    void  SetOnTestSound        (TestSoundFn fn) { m_onTestSound = std::move (fn); }

    // Routes every owned dropdown's popup menu through the supplied
    // DxuiHwndSource's popup-host pool so the menu HWND escapes the page's
    // clipping bounds. Pass nullptr to revert to the in-panel PaintMenu path.
    void  SetPopupHost          (DxuiHwndSource * host);

    // The renderer Layout measures the labels with. Without one it measures
    // through the popup host, so only a test has a reason to set it.
    void  SetTextRenderer       (IDxuiTextRenderer * renderer) { m_textRenderer = renderer; }

    void  Layout                (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Rebuild               ();

    // Sets the visibility of the disk drive and tape settings and lays the
    // page out again without gaps. The rule is visible between the two.
    void  SetVisibleSections    (bool disk, bool tape);
    bool  IsDiskSectionVisible  () const { return m_isDiskSectionVisible; }
    bool  IsTapeSectionVisible  () const { return m_isTapeSectionVisible; }

    // Test / wiring accessors.
    DxuiComboBox          & WriteModeDropdown    () { return m_writeMode; }
    DxuiComboBox          & GetMechanismDropdown () { return m_mechanism; }
    DxuiToggle            & GetDriveAudioToggle  () { return m_driveAudio; }
    DxuiToggle            & GetFastTapeToggle    () { return m_fastTape; }
    DxuiButton            & GetRestoreDefaultsButton () { return m_reset; }

    const DxuiToggle      & GetDriveAudioToggle  () const { return m_driveAudio; }
    const DxuiToggle      & GetFastTapeToggle    () const { return m_fastTape; }
    const DxuiComboBox    & WriteModeDropdown    () const { return m_writeMode; }
    const DxuiComboBox    & GetMechanismDropdown () const { return m_mechanism; }

    DxuiToggle            & GetFastFloppyToggle  ()       { return m_fastFloppy; }
    const DxuiToggle      & GetFastFloppyToggle  () const { return m_fastFloppy; }

private:
    static RECT  MakeRect (int l, int t, int w, int h);

    IDxuiTextRenderer * GetMeasuringRenderer () const;
    int                 GetLabelColumnPx     (const DxuiDpiScaler & scaler) const;

    void  ApplyDriveAudioChildEnabled (bool enabled);
    void  ConfigureVolumeSlider       (DxuiSlider & slider, const RECT & rect);
    void  ConfigurePanSlider          (DxuiSlider & slider, const RECT & rect);
    void  ResetPageToDefaults         ();

    SettingsPanelState         * m_state        = nullptr;
    TestSoundFn                  m_onTestSound;
    IDxuiTextRenderer          * m_textRenderer = nullptr;
    DxuiHwndSource             * m_popupHost    = nullptr;

    // The last Layout's rect and scaler, for a change in what is visible.
    bool           m_isDiskSectionVisible = true;
    bool           m_isTapeSectionVisible = true;
    bool           m_hasLayout            = false;
    RECT           m_lastRect             = {};
    DxuiDpiScaler  m_lastScaler;

    DxuiLabel                        m_writeModeLabel;
    DxuiLabel                        m_floppyLabel;
    DxuiLabel                        m_audioLabel;
    DxuiLabel                        m_mechLabel;
    DxuiLabel                        m_motorLabel;
    DxuiLabel                        m_headLabel;
    DxuiLabel                        m_doorLabel;
    DxuiLabel                        m_panOneLabel;
    DxuiLabel                        m_panTwoLabel;
    DxuiLabel                        m_tapeLabel;
    DxuiLabel                        m_diskHeading;
    DxuiLabel                        m_tapeHeading;
    DxuiDivider                      m_tapeDivider;

    DxuiComboBox                     m_writeMode;
    DxuiComboBox                     m_mechanism;
    DxuiToggle                       m_driveAudio;
    DxuiToggle                       m_fastFloppy;
    DxuiToggle                       m_fastTape;
    DxuiToggle                       m_tapeAutoStop;
    DxuiToggle                       m_tapeIdleStop;
    DxuiComboBox                     m_tapeWavFormat;
    DxuiInfoTip                      m_tapeWavFormatInfo;
    DxuiSlider                       m_tapeVolume;
    DxuiLabel                        m_tapeVolumeLabel;
    DxuiLabel                        m_tapeAutoStopLabel;
    DxuiLabel                        m_tapeIdleStopLabel;
    DxuiLabel                        m_tapeWavFormatLabel;
    DxuiSlider                       m_motorVol;
    DxuiSlider                       m_headVol;
    DxuiSlider                       m_doorVol;
    DxuiSlider                       m_panOne;
    DxuiSlider                       m_panTwo;
    DxuiIconButton                   m_motorPlay;
    DxuiIconButton                   m_headPlay;
    DxuiIconButton                   m_doorPlay;
    DxuiIconButton                   m_panOnePlay;
    DxuiIconButton                   m_panTwoPlay;
    DxuiButton                       m_reset;
};
