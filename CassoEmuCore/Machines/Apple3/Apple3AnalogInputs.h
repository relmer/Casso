#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/ObserverSlots.h"
#include "Debugger/IDiagnosticsProvider.h"

class Apple3TimeBase;
class HeldInputWatch;
class IInputEventSink;
class InputJournal;
struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3AnalogInputs
//
//  The A/D converter and the joystick switches. $C058/9, $C05E/F and
//  $C05A/B clear and set the three input select bits; $C05C charges the
//  ramp and $C05D starts it. $C066 bit 7 is 1 from the start until the ramp
//  passes the selected input's voltage, a time proportional to the voltage.
//
//  SOS times the ramp with VIA D's timer 2 from 360 and divides the count by
//  8 (SOS 1.3, AD.READ), so an input that reads v from 0 to 255 times out
//  360 + 8v microseconds after the start, and ground at once. The battery,
//  the open input and the reference voltage have no documented reading:
//  they read 200, 255 and 255.
//
//  $C060-$C063 bit 7 is a joystick switch, 1 while pressed: $C060 port B
//  switch 1, $C061 port A switch 0, $C062 port B switch 0, $C063 port A
//  switch 1.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3AnalogInputs : public IMachineState, public IDiagnosticsProvider
{
public:
    static constexpr Word      kFirstSwitch      = 0xC058;
    static constexpr Word      kLastSwitch       = 0xC05F;
    static constexpr Word      kFirstButton      = 0xC060;
    static constexpr Word      kLastButton       = 0xC063;
    static constexpr int       kAxisCount        = 4;          // port A X, port B X, port A Y, port B Y
    static constexpr int       kButtonCount      = 4;
    static constexpr size_t    kReadSlotCount    = 8;          // $C060-$C067
    static constexpr uint32_t  kOffsetMicros     = 360;
    static constexpr uint32_t  kMicrosPerStep    = 8;
    static constexpr Byte      kCentered         = 128;
    static constexpr size_t    kPortCount        = 2;          // port A, port B
    static constexpr int       kNoPlayer         = -1;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('A', '3', 'A', 'D');
    static constexpr uint16_t  kStateVersion = 1;

    explicit Apple3AnalogInputs (const Apple3TimeBase & timeBase);

    bool      IsSwitchAddress (Word address) const { return address >= kFirstSwitch && address <= kLastSwitch; }
    void      HandleSwitch    (Word address);

    bool      IsTiming        () const;
    bool      IsButtonPressed (Word address) const;

    //  Host input: an axis 0-255, and a switch.
    void      SetAxis         (int axis, Byte value);

    Byte      GetAxis         (int axis) const { return (axis >= 0 && axis < kAxisCount) ? m_axes[(size_t) axis] : kCentered; }
    void      SetButton       (int button, bool isPressed);

    Byte      GetSelection    () const { return m_selection; }

    //  The microseconds the selected input's ramp takes.
    uint32_t  GetRampMicros   () const;

    //  Reverse execution. While a journal is attached, a ramp start and a
    //  switch read record the axis or switch another thread changed since
    //  the last read of it, and a replay puts each back. Attaching takes
    //  the current values as the last read.
    void      SetInputJournal  (InputJournal * journal);
    void      ObserveButton    (Word address);

    //  The debugger's input log: a read of a joystick switch or of the A/D
    //  timeout is reported when its bit 7 differs from the last read of it.
    void      SetInputEventSink (ObserverSlot slot, IInputEventSink * sink) { m_inputSinks.Set (slot, sink); }
    void      NoteSwitchRead    (Word address, Byte value);

    //  Input held behind live: a read of a joystick switch or of the A/D
    //  timeout is checked against the held line of the player whose joystick
    //  is in the port. The players are set on the UI thread; kNoPlayer is an
    //  empty port.
    void      SetHeldInputWatch (HeldInputWatch * watch) { m_heldInputWatch = watch; }
    void      SetPortPlayer     (size_t port, int player);
    void      CheckHeldInput    (Word address) const;

    void      SampleHostInputs ();
    bool      ApplyInput       (const InputRecord & record);

    HRESULT   SaveState       (StateWriter & writer) const override;
    HRESULT   LoadState       (StateReader & reader) override;

    // IDiagnosticsProvider
    std::string  GetDiagnosticsId    () const override { return "apple3.joystick"; }
    std::string  GetDiagnosticsTitle () const override { return "Joystick ports"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

private:
    const Apple3TimeBase         & m_timeBase;
    Byte                           m_selection   = 0;
    uint64_t                       m_rampStart   = 0;
    uint64_t                       m_rampEnd     = 0;
    std::array<Byte, kAxisCount>   m_axes        = { kCentered, kCentered, kCentered, kCentered };
    std::array<bool, kButtonCount> m_buttons     = {};

    InputJournal                 * m_inputJournal   = nullptr;
    std::array<Byte, kAxisCount>   m_observedAxis   = { kCentered, kCentered, kCentered, kCentered };
    std::array<bool, kButtonCount> m_observedButton = {};

    HeldInputWatch                            * m_heldInputWatch = nullptr;
    std::array<std::atomic<int>, kPortCount>    m_portPlayers    = { 0, 1 };

    ObserverSlots<IInputEventSink>    m_inputSinks;
    std::array<Byte, kReadSlotCount>  m_lastSwitchBit = {};   // per address from $C060: 0 not read yet, 1 bit 7 clear, 2 set

    void      ObserveAxis      (int axis);
    void      ObserveSwitch    (int button);
    int       GetSelectedAxis  () const;
};
