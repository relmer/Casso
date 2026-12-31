#pragma once

#include "Pch.h"

#include "Config/DebuggerSettings.h"

#include "Core/JsonValue.h"
#include "Config/CrtTypes.h"
#include "Config/DiskInspectorPrefs.h"
#include "Config/PrinterWindowPrefs.h"
#include "Config/RealSpeedDiskList.h"
#include "Shell/Input/MachineKeys.h"
#include "Ui/UiCommandTypes.h"
#include "Ui/ColorUtil.h"

class IFileSystem;





////////////////////////////////////////////////////////////////////////////////
//
//  PrefsWindow
//
//  The windows that edit the global preferences.
//
////////////////////////////////////////////////////////////////////////////////

enum class PrefsWindow
{
    MachineConfig,
    Settings
};





////////////////////////////////////////////////////////////////////////////////
//
//  GlobalUserPrefs
//
//  Singleton (in the lifetime sense, not the global-state sense) of all
//  non-machine-specific user preferences. Mirrors the global section of
//  the unified user preferences JSON persisted by UserConfigStore.
//
//  Missing-field tolerance: any absent leaf falls back to its in-struct
//  default. Unknown fields are preserved and re-emitted on Save so user
//  edits made by a newer Casso build aren't silently dropped by an
//  older build.
//
////////////////////////////////////////////////////////////////////////////////

struct GlobalUserPrefs
{
    int          version = 1;                          // $cassoGlobalPrefsVersion

    std::string  activeTheme         = "Skeuomorphic"; // FR-030 default
    std::string  lastSelectedMachine;                  // empty == none

    // Whether the display rides a period CRT monitor's curved glass. Default
    // ON; the Settings theme page checkbox drops the monitor and puts the
    // picture back on a flat rect. It governs the MONITOR only -- the 3D
    // drives are not optional and render either way. Skeuo themes only:
    // compact themes never draw the scene regardless. (Replaces the retired
    // skeuoMonitorFrame / deskScene keys, both ignored when loading.)
    bool         crtMonitor          = true;

    // Whether the Apple /// itself is on the desk with its monitor and drives.
    // The case is there only while the monitor is shown.
    bool         showApple3Case      = true;
    bool         IsApple3CaseOnDesk  () const { return crtMonitor && showApple3Case; }

    // Whether the drives collapse off the bottom of the window until the
    // pointer comes near the bottom edge, the way they do in fullscreen. While
    // collapsed they reserve no space, and the picture takes the room. Every
    // theme, flat or desk scene.
    bool         autoHideDrives      = true;

    // The status bar along the bottom of the window.
    bool         showStatusBar       = true;

    // The //c's switch bar under the drives. Only a machine with case switches
    // has one.
    bool         showSwitchBar       = true;

    // Whether Casso Explorer has been opened, which stops its toolbar
    // button's sparkle.
    bool         explorerButtonTried = false;

    // Where the floppy drives and the hard disks go: "auto", "desk" or
    // "bar" (DeskDrivePlan::ParsePlace).
    std::string  deskFloppies        = "auto";
    std::string  deskHardDisks       = "auto";

    // The cassette recorder is in the drive dock rather than on the desk.
    bool         recorderInDock      = false;

    // Two floppies on the desk stack beside the monitor rather than under it.
    bool         deskFloppyPairBeside = false;

    // The drive bar's zoom, Ctrl+wheel over it: every widget on the bar is
    // drawn at the window's scale times this. ShellChrome::GetDriveBarZoom
    // clamps it to the bar's limits.
    float        driveBarZoom        = 1.0f;

    // The frames-per-second readout over the picture.
    //
    // OFF UNTIL ASKED FOR, in every build. It used to default on in a debug
    // build, on the reasoning that the build being worked on wants the number
    // in view. It is a debugging instrument either way, and one that sits on
    // the picture; a debug build is what the scene is normally LOOKED at in,
    // so defaulting it on put an overlay across most of the looking. Turn it
    // on from the View menu when there is a question for it to answer, and the
    // stored value wins from then on.
    bool         showFrameRate       = false;

    // The scene view -- orbit, zoom and pan -- written across the middle of
    // the picture.
    //
    // A REPORTING AID, not a measurement. A render fault in the desk scene is
    // usually only visible from one angle, and a screenshot does not carry the
    // angle it was taken from: reproducing it then means guessing the pose,
    // which wastes the reporter's time when the guess is wrong. With the pose
    // printed on the picture, any screenshot is self-describing and the view
    // can be restored exactly.
    //
    // Same default rule as the frame rate, and the same persistence: off until
    // asked for, then remembered. It earned its keep -- the CRT-to-bezel
    // hunt was reproduced from a pose read straight off a screenshot -- but a
    // line of numbers across the middle of the picture is for the report, not
    // for the ordinary view.
    bool         showSceneView       = false;

    // Multisampling for the 3D desk scene, in SAMPLES: 1 (off), 2, or 4. It
    // costs real GPU -- the whole scene is drawn into a target this many times
    // over -- and how much depends on the machine and the window size, so it
    // is a user choice rather than a constant. Global, not per machine or per
    // monitor: it describes the host's graphics budget, and nothing about the
    // emulated hardware. Values outside the set are clamped down to the
    // nearest supported one on load.
    int          sceneAntiAliasing   = 4;

    // Disk II audio asset download consent. Tri-state string:
    //   "ask"     -- user has never been prompted (default)
    //   "allow"   -- silently re-fetch missing audio assets
    //   "decline" -- skip the prompt, leave audio assets missing
    // AssetBootstrap::CheckAndFetchDiskAudio reads + writes this.
    std::string  audioDownloadConsent  = "ask";

    // Whether to offer a replacement for a ROM Casso itself installed and
    // has since updated. The machine boots on the old file, so the offer
    // is optional: "ask" until the user skips it, then "decline".
    // AssetBootstrap::RunStartupDownloader reads + writes this.
    std::string  romRefreshConsent     = "ask";

    // THE INPUT MAPPING IS PER MACHINE NOW, in each machine's $cassoUiPrefs
    // block (see MachineInputPrefs). These three are what 1.22 and earlier
    // wrote here, and they stay for two reasons: a machine that has never had
    // its own mapping stored falls back to them, so an upgrade does not drop
    // the setting; and they round-trip untouched, so an older build reading
    // this file still finds the value it left. Nothing updates them once a
    // machine stores its own, so an older build sees the pre-upgrade setting
    // rather than the current one.
    //
    // inputMappingMode is the pre-split combined value, itself migrated from
    // the legacy bool "mapArrowsToJoystick"; arrowsToJoystick and
    // pointerMapping are the split pair it migrated into on load.
    InputMappingMode  inputMappingMode = InputMappingMode::Off;
    bool              arrowsToJoystick = false;
    InputMappingMode  pointerMapping   = InputMappingMode::Off;

    // HOW FAR EACH MONITOR'S BEZEL IS TILTED, in radians, keyed by the
    // monitor's catalog name. A property of the MONITOR rather than of the
    // machine, for the same reason its phosphor is: stand the same tube in
    // front of another machine and it is still tilted the way it was left.
    std::map<std::string, float>  monitorTilt;

    // GAME CONTROLLERS: each DirectInput unit's calibration, and later each
    // model's profiles and dead zone. Held as the document rather than parsed
    // here, so ControllerProfileStore owns its layout and a member this build
    // does not know survives a save. Null when nothing has been saved.
    JsonValue                     controllers;

    // THE JOYPORT SETTING THAT PER-PLAYER MODES REPLACED, read once: a saved
    // "siriusJoyport" puts the players in the Joyport's jacks, and empty,
    // never set, reads the launched machine's own older value instead
    // (PlayerModeRules::MigrateAdapter). The saved player modes mark it read,
    // and the migration then clears it, which removes the key on the next save.
    std::string                   gamePortAdapter;

    // Text color used when the Color monitor is active (the monochrome
    // monitors derive their text from the phosphor tint instead). White is
    // the default; Green / Amber tint only the text; Custom uses the RGB in
    // colorMonitorTextCustomArgb. Set from the Machine configuration > CRT effects.
    ColorMonitorTextMode  colorMonitorTextMode       = ColorMonitorTextMode::White;
    uint32_t              colorMonitorTextCustomArgb = ColorUtil::kWhiteArgb;

    // The user's own CRT adjustments, keyed by monitor and color mode as
    // "<monitorConfigName>/<mode>". SPARSE: only fields the user has
    // deliberately changed are present, and an absent field keeps following
    // the monitor preset and the active theme. Only pairs with at least one
    // override are stored.
    //
    // Build the key with CrtResolver::MakeKey rather than joining it here,
    // and resolve a picture with CrtResolver::Resolve. The monitor segment
    // is a frozen MonitorSpec::configName, so a stored key stays valid for
    // the life of that monitor in the catalog.
    std::map<std::string, CrtOverrides>  crtOverrides;

    struct WindowBounds
    {
        int   x = 0;
        int   y = 0;
        int   w = 0;
        int   h = 0;

        // Whether the window was MAXIMIZED when this placement was saved.
        // The rect above stays the NORMAL (restored) rect either way -- a
        // maximized window's own rect is the monitor's, and persisting that
        // as the windowed placement is the classic way to lose the user's
        // real window size.
        bool  maximized = false;
    };

    struct
    {
        bool        fullscreen = false;

        // Per-monitor-topology window placement. Key is the topology
        // hash from WindowPlacementProfile::BuildTopologyKey so a
        // single-monitor laptop layout and a docked multi-monitor
        // layout each get their own remembered bounds.
        std::map<std::string, WindowBounds>  placements;

        // The debugger window's own bounds, keyed the same way. It is a
        // window the user places, so it is remembered like the main one.
        std::map<std::string, WindowBounds>  debuggerPlacements;

        // The keys this session's user placed, which are the only ones a
        // save writes: another Casso may have recorded a placement since
        // this one read the file, and a window this one merely opened where
        // it was told must not write that back over it. Not persisted.
        std::vector<std::string>             touched;
        std::vector<std::string>             touchedDebugger;
    } window;

    // Most-recently-used disk image absolute paths, most-recent-first,
    // capped at 16 entries. Populated by AssetBootstrap / DiskManager /
    // BootDiskPicker; consumed by the themed boot-disk picker. Malformed
    // entries (non-string or empty) are dropped silently on load.
    std::vector<std::string>  recentDisks;

    // Parallel to recentDisks: the wall-clock time each disk was last
    // loaded (Unix seconds; 0 == unknown). Same order and length as
    // recentDisks. A legacy prefs file without this key loads as empty,
    // so every recent disk starts with an unknown (0) load time.
    std::vector<std::int64_t>  recentDiskLoadedAt;

    // The disks that load at real speed while fast floppies are on, matched
    // by path or by contents.
    std::vector<RealSpeedDiskEntry>  realSpeedDisks;

    // The folder the last created disk image landed in (UTF-8 absolute
    // path). The create dialog opens here next time; empty or vanished
    // falls back to Documents\Casso Disks.
    std::string  lastDiskCreateFolder;

    // Host print-service preferences (Machine configuration > Printing, FR-011). Global --
    // host print services are shared by every machine. The delivery
    // destination is no longer a stored preference: Print always targets a
    // Windows printer and Save always writes a PNG through the file dialog
    // (default folder <Pictures>\Casso Prints). Dot style is stored as the
    // contract's string token (like audioDownloadConsent).
    int          printOutputDpi   = 576;          // 288 | 576 (FR-028)
    std::string  printDotStyle    = "ink";        // "ink" | "plain" (FR-027)

    // ImageWriter II mechanical-sound preferences (Machine configuration > Printing audio,
    // FR-034). `enabled` is the printer-sound master toggle (on by default);
    // when off the printer bus is silent (the shared "Drive audio" master
    // enable still gates it above this). Volume 0..1 (default matches
    // PrinterAudioSource::kDefaultVolume). By default the sound auto-pans to
    // follow the preview window; panOverride pins a fixed pan (-1 left .. +1).
    bool         printerAudioEnabled      = true;
    float        printerAudioVolume       = 0.80f;
    bool         printerAudioPanOverride  = false;
    float        printerAudioPan          = 0.0f;   // -1 .. +1, used when override is on

    // WHAT THE SCREENSHOT COMMAND CAPTURES, and where it puts the file
    // (Machine configuration > Printing, and Settings > Screenshots). Global: they describe the host
    // and the user's habits, nothing about the emulated hardware.
    //
    // The mode is stored as ScreenshotModeToken's spelling rather than an
    // index, for the reason printDotStyle stores "ink": the radio order can
    // change in a later release, and an index would silently repoint every
    // existing user's setting with nothing to diagnose. An unrecognized value
    // loads as the default and is re-emitted normalized -- unlike an unknown
    // KEY, which round-trips untouched.
    //
    // An empty folder means "the default destination", so the default can move
    // in a later release without stranding anyone on a stale path.
    std::string  screenshotMode           = "scene";
    bool         screenshotSaveFile       = true;
    std::string  screenshotFolder;

    // What the debugger keeps between sessions, under the same keys as before.
    DebuggerSettings  debugger;
    DebuggerSettings  debuggerAsRead;     // `debugger` as FromJson read it; while the two are equal a save writes the file's
    mutable bool      isDebuggerChanged = false;   // a save found `debugger` changed; from then on every save writes this object's

    // Master output volume (the chrome toolbar's slider + mute): one gain over
    // the completed audio mix, so speaker, drives, printer, and Mockingboard
    // scale together. Mute keeps the slider value; the mix just gets gain 0.
    float        masterVolume             = 1.0f;   // 0 .. 1
    bool         masterMuted              = false;

    // THE SETTINGS SHEET'S SIZE as the user last left it, in DIPs so it means
    // the same on a monitor of another scale. 0 means never resized, and the
    // sheet opens at its design size. Restored clamped to the sheet's limits
    // and to the monitor's work area.
    int          settingsWidthDip         = 0;
    int          settingsHeightDip        = 0;

    // The same for the Machine configuration window.
    int          machineConfigWidthDip    = 0;
    int          machineConfigHeightDip   = 0;

    //  The keyboard shortcuts the user changed: command name to its list of
    //  saved stroke text (ShortcutSet::Overrides). An empty list is a command
    //  whose shortcuts were removed.
    std::map<std::string, std::vector<std::string>>  shortcuts;

    //  The PC keys for the Apple keys and the joystick buttons.
    MachineKeys  machineKeys;

    bool         reverseRecording         = true;
    int          reverseBudgetMb          = 64;
    int          reverseIntervalFrames    = 10;

    // THE UPDATE CHECK. Whether the once-a-day check runs at all; when it last
    // ran (Unix seconds, 0 == never); the newest release it found, so the
    // title-bar indicator can show between checks without a request; and the
    // release the user chose to skip. Both versions are bare "1.30.0" strings,
    // empty when unknown or nothing is skipped.
    bool          autoUpdateCheck          = true;
    std::int64_t  lastUpdateCheckUtc       = 0;
    std::string   latestKnownVersion;
    std::string   skippedVersion;

    // Whether each machine's state is saved at exit and on a switch away
    // from it, and resumed at startup and on a switch to it.
    bool          autoSaveMachineState     = true;

    // Whether the lists of machines have the experimental ones, which are for
    // testing. Set by editing UserPrefs.json; Settings has no control for it.
    bool          showExperimentalMachines = false;

    // AN UPDATE APPLIED WHEN CASSO CLOSES. The version it installs and how
    // ("zip" or "msix"), empty when none is waiting, and the failure of a zip
    // swap at exit as an UpdateFailure value (0 == none), for the next launch
    // to report.
    std::string   pendingUpdateVersion;
    std::string   pendingUpdateKind;
    int           pendingUpdateFailure     = 0;

    // Sets the update check and pending update fields above to those of `other`.
    void  CopyUpdateFieldsFrom (const GlobalUserPrefs & other);

    static constexpr size_t       kWindowCount           = 2;
    static constexpr PrefsWindow  kWindows[kWindowCount] = { PrefsWindow::MachineConfig, PrefsWindow::Settings };

    // Sets the fields a window changes ahead of its OK to those of `other`.
    // Machine configuration: the CRT overrides, the Color monitor's text
    // color and the printing fields. Settings: the screenshot fields.
    void  CopyMachineConfigEditsFrom (const GlobalUserPrefs & other);
    void  CopySettingsEditsFrom      (const GlobalUserPrefs & other);
    void  CopyEditsFrom              (PrefsWindow window, const GlobalUserPrefs & other);

    // Whether any of those fields differs from `other`'s.
    bool  HasMachineConfigEdits      (const GlobalUserPrefs & other) const;
    bool  HasSettingsEdits           (const GlobalUserPrefs & other) const;
    bool  HasEdits                   (PrefsWindow window, const GlobalUserPrefs & other) const;

    // The disk inspector window's state (FR-080).
    DiskInspectorPrefs  diskInspector;

    // The printer window's position and size, saved when it hides or closes.
    PrinterWindowPrefs  printerWindow;

    // Unknown JSON keys round-trip back to disk untouched.
    std::vector<std::pair<std::string, JsonValue>>  unknownPassthrough;


    HRESULT     Load     (const std::wstring & baseDir,
                          IFileSystem        & fs);

    // Writes every field, except the placements and debugger settings this
    // object didn't change, which MergeUntouched takes from the file.
    HRESULT     Save     (const std::wstring & baseDir,
                          IFileSystem        & fs) const;

    //  Takes the placements `onDisk` has for keys this object never set, and
    //  the debugger settings when this object's are as it read them. Save
    //  calls it, so that it never drops another instance's arrangement.
    //  SaveChanges and UserConfigStore write only the keys that changed, and
    //  don't need it.
    void        MergeUntouched (const GlobalUserPrefs & onDisk);

    //  Marks the debugger settings as this object's once they differ from
    //  what was read. Save calls it before copying this object, so a
    //  setting changed and then changed back is written, not replaced by the
    //  file's in-between value.
    void        NoteDebuggerChange () const { isDebuggerChanged = isDebuggerChanged || !(debugger == debuggerAsRead); }

    // Writes only the fields that differ from `loaded`, the prefs as this
    // Casso loaded them, so another running Casso's changes stay in the file.
    // Writes nothing when none differ.
    HRESULT     SaveChanges (const std::wstring    & baseDir,
                             IFileSystem           & fs,
                             const GlobalUserPrefs & loaded) const;

    // Writes every field as it is in this object.
    HRESULT     WriteAll (const std::wstring & baseDir,
                          IFileSystem        & fs) const;

    JsonValue   ToJson   () const;
    HRESULT     FromJson (const JsonValue & v);

    // Revert the Color-monitor text color to its default (White). The
    // custom ARGB is intentionally left intact so re-selecting "Custom"
    // restores the user's last-picked color. Used by the Display page's
    // Restore-defaults action; keeping it here makes the durable behavior
    // unit-testable without the (D3D-bound) Settings UI.
    void        ResetColorMonitorTextToDefault ();

    static std::wstring  GetFilePath (const std::wstring & baseDir);

    //  One monitor and mode's overrides, as the prefs file has them; Casso
    //  Explorer saves its own in the same form.
    static JsonValue    CrtOverridesToJson   (const CrtOverrides & o);
    static void         CrtOverridesFromJson (const JsonValue & obj, CrtOverrides & o);


private:
    static bool         TryGetBoolOpt   (const JsonValue   & obj,
                                      const std::string & key,
                                      bool                fallback);
    static double       GetNumberOpt (const JsonValue   & obj,
                                      const std::string & key,
                                      double              fallback);
    static int          GetIntOpt    (const JsonValue   & obj,
                                      const std::string & key,
                                      int                 fallback);
    static std::string  GetStringOpt (const JsonValue   & obj,
                                      const std::string & key,
                                      const std::string & fallback);

    static JsonValue  PlacementsToJson      (const std::map<std::string, WindowBounds> & placements);
    static JsonValue  RecentDisksToJson     (const std::vector<std::string> & recentDisks);
    static JsonValue  RecentDiskTimesToJson (const std::vector<std::int64_t> & loadedAtUnix);

    static const char *           ColorTextModeToString   (ColorMonitorTextMode mode);
    static ColorMonitorTextMode   ColorTextModeFromString (const std::string & s, ColorMonitorTextMode fallback);

    static void         ReadCrtOverrides     (const JsonValue & v,
                                              std::map<std::string, CrtOverrides> & out);
    static void         PlacementsFromJson  (const JsonValue                     & placementsObj,
                                             std::map<std::string, WindowBounds> & placements);
    static void         RecentDisksFromJson (const JsonValue          & recentArr,
                                             std::vector<std::string> & recentDisks);
    static void         RecentDiskTimesFromJson (const JsonValue           & loadedArr,
                                                 std::vector<std::int64_t> & loadedAtUnix);
    static JsonValue     FolderMapToJson     (const std::map<std::string, std::vector<std::string>> & folders);
    static void          FolderMapFromJson   (const JsonValue & object, std::map<std::string, std::vector<std::string>> & folders);
    static void          ShortcutsFromJson   (const JsonValue & object, std::map<std::string, std::vector<std::string>> & commands);
    static JsonValue     MachineKeysToJson   (const MachineKeys & keys);
    static void          MachineKeysFromJson (const JsonValue & object, MachineKeys & keys);
    static JsonValue     AppleKeysToJson     (const AppleKeyPair & keys);
    static AppleKeyPair  AppleKeysFromJson   (const JsonValue & object);
};
