#pragma once

#include "Pch.h"

#include "Controllers/ControllerInputService.h"
#include "Controllers/GamePortInputMixer.h"
#include "Controllers/InputModeRules.h"
#include "Shell/Components/ShellControllers.h"
#include "Shell/Components/ShellMouseInput.h"
#include "Shell/HeldHostInputs.h"
#include "Shell/Input/AppleKeyMapping.h"
#include "Shell/Input/CapsLockTracker.h"
#include "Shell/Input/MachineKeys.h"
#include "Shell/MachineGamePortSink.h"
#include "Ui/UiCommandTypes.h"

class IInputHost;
class JsonValue;
class MachineHost;
class ShellDebugger;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellInput
//
//  Host input to the guest: the keys, Caps Lock and paste; the game port's
//  paddles and buttons from the arrow keys, the mouse and game controllers;
//  the //c mouse; the players' slots and the Joyport; and the input held
//  back behind live. The window's own handlers decide what is the chrome's
//  and hand the rest here. What the chrome, the window and the preferences
//  do for it goes through IInputHost; behind live it asks the debugger's
//  divergence gate.
//
////////////////////////////////////////////////////////////////////////////////

class ShellInput
{
public:

    ShellInput (IInputHost & host, MachineHost & machine, ShellDebugger & debugger);
    ~ShellInput();

    // The game port's sink and the controller stack, brought up once the
    // window and the machine exist, and torn down before the window goes:
    // the thread stops first, so nothing is inside the service when it goes.
    // Stop also saves what automatic calibration learned this session.
    HRESULT  Start ();
    void     Stop  ();

    // The viewport's keys and mouse, after the chrome has passed on them.
    bool  HandleViewportKey   (const DxuiKeyEvent   & ev);
    bool  HandleViewportMouse (const DxuiMouseEvent & ev);

    // The keys. ReleaseGuestKeys lets go of the latch, auto-repeat and
    // modifiers on focus loss, since the matching key-ups will never arrive;
    // ReleaseInputsLetGoBehindLive releases each key or mouse button the user
    // let go of while the machine was behind live, once it is live again.
    // ApplyAppleModifierKeys mirrors the host's Alt and Shift onto the //e's
    // Open- and Solid-Apple keys and Shift.
    void  ReleaseGuestKeys             ();
    void  ReleaseInputsLetGoBehindLive ();
    void  ApplyAppleModifierKeys       (WPARAM vk, bool keyDown);
    void  ApplyApple3ModifierKeys      ();

    // The Apple keys down on the host's keyboard, by the running machine's
    // layout.
    AppleKeyMapping::AppleKeys  GetHostAppleKeys () const;

    // Paste the clipboard's text into the guest keyboard with Caps Lock
    // applied, and say so when that changed the text. Ctrl+V and Edit > Paste.
    void  PasteClipboardText ();

    // PASTE's text, typed as a paste of the clipboard is. QueuePasteText may
    // be called from any thread and posts (UINT) AppMessage::ShellPasteText; the window calls
    // DeliverQueuedPaste for it on the UI thread.
    void  QueuePasteText     (const std::wstring & text);

    // The characters queued by QueuePasteText or pasted that the guest
    // hasn't read yet.
    size_t  GetPasteRemaining  ();
    void    DeliverQueuedPaste ();

    // Hands the //e keyboard the real time that has passed since the previous
    // CPU-thread frame, which is what its auto-repeat cadence runs on. Not
    // driven off the guest clock: Double would then repeat twice as fast and
    // Maximum, which is uncapped, faster than anyone can type against.
    void  TickKeyboardAutoRepeat ();

    // Whether the //e and //c Caps Lock key is down, and the keys and mouse
    // button the machine has down.
    CapsLockTracker  & GetCapsLock        () { return m_capsLock; }
    HeldHostInputs   & GetHeldHostInputs  () { return m_heldHostInputs; }

    // The input modes. The arrow keys and the pointer are two orthogonal
    // stand-ins: SetPointerMapping sets the pointer (Off, Paddle or Mouse);
    // ToggleInputMappingMode selects a mode from the Machine menu, or turns
    // mapping off when it is already the active one; CycleInputMappingMode
    // advances Off -> Joystick -> Paddle -> Off. SyncInputModeUi rebuilds the
    // picker and saves the mode for the machine. With a connected mouse and
    // no pointer mapping chosen, the //c defaults the pointer to Mouse.
    void              SetPointerMapping             (InputMappingMode pointer);
    void              ToggleInputMappingMode        (InputMappingMode target);
    void              CycleInputMappingMode         ();
    void              SyncInputModeUi               ();
    void              ApplyDefaultPointerForMachine ();
    InputMappingMode  GetPointerMode                () const { return m_pointerMode; }
    bool              IsArrowsJoystick              () const { return m_arrowsJoystick; }

    // Whether the arrow keys and X and Z drive the joystick: the mapping is
    // on, and the machine has a joystick.
    bool              IsDrivingJoystickFromKeys     () const;

    // The single mode the legacy toggle button displays: the pointer
    // mapping when active, else Joystick when the keys mapping is on.
    InputMappingMode  GetDisplayInputMode () const
    {
        return (m_pointerMode != InputMappingMode::Off) ? m_pointerMode
             : (m_arrowsJoystick ? InputMappingMode::Joystick : InputMappingMode::Off);
    }

    // The line the input-mode bar carries while the keys or the mouse drive
    // the game port, and empty when neither does, which is what decides
    // whether the bar and its band exist at all.
    std::wstring  GetStandInBannerText () const;

    // The PC keys for the Apple keys and the joystick buttons, on the UI
    // thread. IsJoystickButtonKey is true while a key is a joystick button in
    // joystick mode.
    const MachineKeys  & GetMachineKeys       () const { return m_machineKeys; }
    void                 SetMachineKeys       (const MachineKeys & keys) { m_machineKeys = keys; }
    AppleKeyFamily       GetAppleKeyFamily    () const { return AppleKeyFamily::AppleII; }
    bool                 IsAppleKeyDown       (AppleKeyId key) const;
    bool                 IsJoystickButtonKey  (WPARAM vk) const;
    bool                 IsJoystickButtonDown (size_t button) const;

    // The running machine's keys. The caller has the machine's lifetime lock.
    MachineKeyFacts      GetMachineKeyFacts  () const;

    // The host mouse as the paddles or the //c mouse. Connected mirrors the
    // machine's mouseConnected preference; disconnected leaves the silicon
    // but feeds it nothing, as an unplugged DB-9 would.
    ShellMouseInput  & GetMouseInput     () { return m_mouseInput; }
    bool               IsMouseConnected  () const { return m_mouseConnected; }
    void               SetMouseConnected (bool connected) { m_mouseConnected = connected; }

    // The game controllers and the players. The controller service is for
    // Machine configuration's Controllers page; null before Start and after
    // Stop.
    ShellControllers        & GetControllers       () { return m_controllers; }
    ControllerInputService  * GetControllerService () const { return m_controllers.GetControllerService(); }

    // The mixer connected to the machine's game port, which Start does; the
    // game port after a machine is built; and the paddles and buttons a
    // submission from another thread left for the UI thread to apply.
    void  ConnectGamePort  ();
    void  OnMachineRebuilt ();
    void  FlushGamePort    ();

    // The input mapping and the controllers, per machine. Adopt seeds the
    // live state from a machine's $cassoUiPrefs block (null for a machine
    // with none, which falls back to the legacy global setting) and touches
    // state only, since the machine-switch path runs it on the CPU thread;
    // both callers sync the chrome on the UI thread afterwards. `machineId`
    // is the machine being entered, which the machine cannot yet answer for.
    // Persist writes the live state back into the current machine's block.
    void  AdoptInputModeForMachine   (const JsonValue * uiPrefs, const std::string & machineId);
    void  PersistInputModeForMachine ();

    // Reachable by a test: Player 1's stand-ins set as saved prefs would
    // have left them.
    void  SetStandIns (bool arrowsJoystick, InputMappingMode pointer);

private:
    void  Paste (const std::wstring * text);

    friend class ShellControllers;
    friend class ShellMouseInput;

    // The keys' parts: the game-port lines a key event drives, the character
    // a typed key latches, and behind live, the latch a held event leaves.
    void                 UpdateJoystickAxesFromKeys    ();
    void                 UpdateJoystickButtonsFromKeys ();
    bool                 HasGamePort                   () const;
    bool                 IsWithheldFromKeyboard        (WPARAM vk) const;
    void                 RouteKeyToGamePort            (const DxuiKeyEvent & ev);
    Byte                 MapHostCharToApple            (WPARAM ch);
    std::optional<Byte>  GetHeldKeyLatch               (const DxuiKeyEvent & ev, bool & outIsMachineKey);

    // True when the host's keyboard layout is a Dvorak variant.
    static bool  IsHostLayoutDvorak ();

    // The mouse button let go of behind live, released once live.
    void  ReleaseMouseButton ();

    // Hands PDL0/PDL1 to whichever host input mode currently drives them.
    void  SyncGamePortAxisOwner ();

    // The combined preset (Joystick = keys only, Paddle and Mouse = pointer
    // only, Off = both off), and what each setter does to the other stand-in
    // with no sync, since the setter syncs once with both already changed.
    void  SetInputMappingMode    (InputMappingMode mode);
    void  SetArrowsJoystick      (bool on);
    void  DropPaddleMode         ();
    void  DropArrowsJoystick     ();
    void  ReleaseArrowKeySources ();
    void  SyncSelectorState      ();

    IInputHost     & m_host;
    MachineHost    & m_machine;
    ShellDebugger  & m_debugger;

    // How the host's arrow keys and pointer stand in for the game port.
    InputMappingMode  m_pointerMode    = InputMappingMode::Off;   // Off/Paddle/Mouse
    bool              m_arrowsJoystick = false;                    // Keys axis
    bool              m_mouseConnected = true;

    // Last arrow key pressed for each emulated joystick axis pair (0 if
    // none). Lets opposing directions resolve last-pressed-wins so a
    // rolling reversal flips the axis instead of canceling to center.
    WPARAM            m_lastHorizontalArrowVk = 0;
    WPARAM            m_lastVerticalArrowVk   = 0;

    // The single writer of the paddles and pushbuttons. Every host input
    // source submits to the mixer; only the sink touches the machine.
    GamePortInputMixer                    m_gamePortMixer;
    std::unique_ptr<MachineGamePortSink>  m_gamePortSink;

    // Physical controllers and the players. Declared after the mixer so they
    // are torn down before it, since the controller service submits to it.
    ShellControllers                      m_controllers { *this };

    // The host mouse as the paddles or the //c mouse.
    ShellMouseInput                       m_mouseInput { *this };

    MachineKeys           m_machineKeys;

    // What the //e's modifier keys do: Open Apple is PB0, Closed Apple is PB1,
    // and Shift is PB2.
    GamePortContribution  m_appleModifierContribution;

    // Whether the left Windows key is down as an Apple ///'s Open Apple. It is
    // tracked from its messages, since the keyboard hook that posts them stops
    // Windows from updating the key's state.
    bool                  m_isLeftWindowsDown = false;

    // The keys and mouse button the machine has down, and those let go of
    // while the host input gate kept the release from it.
    HeldHostInputs        m_heldHostInputs;

    // Whether the //e and //c Caps Lock key is down: down until the first
    // Caps Lock press in this window, the host's from then on. Session-scoped,
    // so a machine switch keeps it and every launch starts over.
    CapsLockTracker       m_capsLock;
    std::mutex            m_queuedPasteMutex;
    std::wstring          m_queuedPaste;
};
