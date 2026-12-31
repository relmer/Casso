#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ControllerTypes
//
//  Plain data shared by every part of game-controller support: how a
//  controller is recognized (model and unit keys), how one of its controls is
//  identified, one normalized reading of all its controls, and what one input
//  source asks of the game port. The rules that use these types live in the
//  classes that own them, not here.
//
////////////////////////////////////////////////////////////////////////////////

enum class ControllerKind
{
    XInput,
    DirectInput,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ControllerFormFactor
//
//  What the device looks like in the hand, which is what the picker draws.
//  Separate from ControllerKind, which says which API reads it: an Xbox pad
//  and a USB gamepad are one shape read two ways, and a flight stick and a
//  gamepad are two shapes read the same way.
//
//  DirectInput reports this in DIDEVICEINSTANCE::dwDevType; XInput needs no
//  detection, being a gamepad by definition.
//
////////////////////////////////////////////////////////////////////////////////

enum class ControllerFormFactor
{
    Gamepad,
    Joystick,   // flight sticks included: one stick with a base
    Wheel
};





enum class ControllerUnitSource
{
    None,
    Serial,
    InstanceGuid,

    //  Superseded by XInputProduct, and still read: a preferences file
    //  written before it names Xbox-class units by slot, and those are moved
    //  onto the product identity of whatever is in that slot when one is.
    XInputSlot,

    //  An Xbox-class unit by vendor and product, "045e:0b13", with ":2" and
    //  on for a second unit of the same product. XInput assigns slots in the
    //  order controllers connect, so a slot is not a controller: powering two
    //  on in the other order swapped every setting keyed by it.
    XInputProduct,
};





enum class ControlKind
{
    Axis,
    Trigger,
    Button,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ControllerModelKey
//
//  Every unit of one controller model shares this key. An XInput key always
//  carries vendor and product 0: every Xbox-class controller shares one key,
//  because XInput reports them all through one fixed layout and because the
//  same controller reports different product IDs on USB and on Bluetooth. Its
//  real IDs reach the user only through ControllerDeviceInfo::description.
//
////////////////////////////////////////////////////////////////////////////////

struct ControllerModelKey
{
    ControllerKind  kind      = ControllerKind::DirectInput;
    Word            vendorId  = 0;
    Word            productId = 0;

    bool operator== (const ControllerModelKey &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ControllerUnitKey
//
//  One physical controller. For XInput, unitId holds the slot Windows put the
//  controller in (0-3), which is all XInput exposes; for DirectInput it holds
//  the HID serial number when the device reports one, otherwise its instance
//  GUID in text form. It is empty for a unit read from a preferences file
//  written before XInput units carried a slot, which means whichever Xbox-class
//  controller is connected.
//
////////////////////////////////////////////////////////////////////////////////

struct ControllerUnitKey
{
    ControllerModelKey    model;
    std::string           unitId;
    ControllerUnitSource  source = ControllerUnitSource::None;

    bool operator== (const ControllerUnitKey &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AxisRole
//
//  What an axis does when it is let go. A centering axis springs back: a
//  stick, and a wheel or a pedal, which may spring back to center or to one
//  end. The others stay where they are left, as a paddle's knob does. See
//  AxisRoleRules for how an axis is classified.
//
////////////////////////////////////////////////////////////////////////////////

enum class AxisRole
{
    Centering,
    Throttle,   // HID Throttle
    Slider,     // HID Slider, or DirectInput's slider type
    Dial,       // HID Dial
    JoystickZ,  // a joystick-class device's Z, by convention its throttle
};





////////////////////////////////////////////////////////////////////////////////
//
//  ControlId
//
//  One control on a controller. index is the axis (0-7: X, Y, Z, Rx, Ry, Rz,
//  slider 0, slider 1), trigger (0-1), button (0-127) or hat (0-3, for the
//  four D-pad kinds).
//
//  role describes an axis as its device's enumeration found it, and is not
//  part of the control's identity: two ControlIds are the same control when
//  their kind and index match, so a binding read from saved prefs, which
//  carries no role, still finds its control in the device's list. Look the
//  role up in that list (AxisRoleRules::GetRole) rather than trusting a copy.
//
////////////////////////////////////////////////////////////////////////////////

struct ControlId
{
    ControlKind  kind  = ControlKind::Button;
    int          index = 0;
    AxisRole     role  = AxisRole::Centering;

    bool operator== (const ControlId & other) const { return kind == other.kind && index == other.index; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  ControllerSample
//
//  One reading of every control, already normalized by the backend that read
//  it: axes in [-1, 1], triggers in [0, 1], and each hat as a set of D-pad
//  direction bits. A sample with connected false is a rest sample.
//
////////////////////////////////////////////////////////////////////////////////

struct ControllerSample
{
    static constexpr int   kAxisCount    = 8;
    static constexpr int   kTriggerCount = 2;
    static constexpr int   kButtonCount  = 128;
    static constexpr int   kHatCount     = 4;

    static constexpr Byte  kHatUp        = 0x01;
    static constexpr Byte  kHatDown      = 0x02;
    static constexpr Byte  kHatLeft      = 0x04;
    static constexpr Byte  kHatRight     = 0x08;

    std::array<float, kAxisCount>     axes      = {};
    std::array<float, kTriggerCount>  triggers  = {};
    std::bitset<kButtonCount>         buttons;
    std::array<Byte, kHatCount>       hats      = {};
    bool                              connected = false;

    bool operator== (const ControllerSample &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ControllerDeviceInfo
//
//  One attached controller as enumeration reports it.
//
////////////////////////////////////////////////////////////////////////////////

struct ControllerDeviceInfo
{
    static constexpr int  kNoXInputSlot = -1;

    ControllerUnitKey       unit;
    std::wstring            description;
    int                     xinputSlot  = kNoXInputSlot;
    ControllerFormFactor    formFactor  = ControllerFormFactor::Gamepad;
    std::vector<ControlId>  controls;
};





////////////////////////////////////////////////////////////////////////////////
//
//  GamePortAdapter
//
//  The device plugged into a machine's 16-pin game I/O socket, as the saved
//  Joyport setting that per-player modes replaced recorded it. It is read
//  once, to move a Joyport that was on into the players' modes.
//
////////////////////////////////////////////////////////////////////////////////

enum class GamePortAdapter
{
    None,
    SiriusJoyport,
};





////////////////////////////////////////////////////////////////////////////////
//
//  JoystickSwitch / JoystickSwitches
//
//  One Atari joystick: four direction switches and a fire button. A set bit
//  is a closed switch. Up and Down are never both closed, nor Left and Right,
//  because a physical stick cannot close both.
//
////////////////////////////////////////////////////////////////////////////////

enum class JoystickSwitch
{
    Up,
    Down,
    Left,
    Right,
    Fire,
    Count,
};

using JoystickSwitches = std::bitset<static_cast<size_t> (JoystickSwitch::Count)>;





////////////////////////////////////////////////////////////////////////////////
//
//  JoyportJacks
//
//  The Joyport's two joystick jacks: [0] the left jack (player 1, selected
//  with AN0 off), [1] the right jack (player 2, AN0 on).
//
////////////////////////////////////////////////////////////////////////////////

struct JoyportJacks
{
    static constexpr size_t  kJackCount = 2;
    static constexpr size_t  kLeftJack  = 0;
    static constexpr size_t  kRightJack = 1;

    std::array<JoystickSwitches, kJackCount>  jack;

    bool operator== (const JoyportJacks &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  GamePortContribution
//
//  What one input source asks of the game port. Each paddle axis is held on
//  its own: an absent axis means the source does not drive that axis, so two
//  sources, or two controllers merged into one source, can hold PDL0 and PDL1
//  separately. Buttons are PB0, PB1 and PB2, and PB3, which is the second
//  button of the joystick in an Apple ///'s port B and has no binding.
//
//  `switches` is the Atari joystick one controller's mapping produces, set by
//  the evaluator whatever the machine. `jacks` is set only on the merged
//  controller contribution, and says which controller drives which Joyport
//  jack. `keyJacks` marks the jacks that Player 1's arrow keys drive, which
//  the mixer fills from the keys: on the merged controller contribution, the
//  jacks it gives the keys, and on the arrow keys' own, both jacks while
//  Player 1 plays the keys in a jack.
//
////////////////////////////////////////////////////////////////////////////////

struct GamePortContribution
{
    static constexpr int     kButtonCount = 4;

    // PDL0-PDL3. A machine with fewer (the //c has two) never reads the rest.
    static constexpr size_t  kAxisCount   = 4;

    std::array<std::optional<Byte>, kAxisCount>  paddle;
    std::bitset<kButtonCount>                    buttons;
    JoystickSwitches                             switches;
    std::optional<JoyportJacks>                  jacks;
    std::bitset<JoyportJacks::kJackCount>        keyJacks;

    // The keyboard's Shift key, which is not PB2: a //e reads Shift at $C063
    // with the opposite polarity, and a ][ or ][+ has no Shift line there.
    bool                                         isShiftDown = false;

    bool operator== (const GamePortContribution &) const = default;
};
