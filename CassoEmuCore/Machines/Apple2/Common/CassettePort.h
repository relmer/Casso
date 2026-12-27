#pragma once

#include "Pch.h"
#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"

enum class IoEventKind : Byte;

class HostInputGate;
class ICommEventSink;
class InputJournal;
class ITapeDeckPort;
struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  CassettePort
//
//  The motherboard cassette interface of the ][, ][+ and //e: two jacks on the
//  back panel. Any access to $C020-$C02F toggles the output flip-flop that
//  drives the cassette-out jack. Bit 7 of $C060 (and its mirror $C068) is the
//  comparator on the cassette-in jack; the game port (][, ][+) or the keyboard
//  (//e) decodes those addresses and reads the level from this device.
//
//  The port passes signal only. A device plugged in receives edges at the bus
//  cycle they happen, and the guest program's code interprets them.
//
////////////////////////////////////////////////////////////////////////////////

class CassettePort : public MemoryDevice, public IMachineState
{
public:
    explicit CassettePort (MemoryBus * bus);

    Byte Read      (Word address) override;
    void Write     (Word address, Byte value) override;
    Word GetStart  () const override { return kFirstOutputAddress; }
    Word GetEnd    () const override { return kLastOutputAddress; }
    void Reset     () override;
    void SoftReset () override;

    void  SetCpuCycleSource (const uint64_t * source) { m_cycleSource = source; }
    void  SetDeck           (ITapeDeckPort * deck)    { m_deck = deck; }

    //  The tape is host input. Each change of level at a read of the input
    //  goes in the journal, and behind live a read returns the level
    //  from the journal, since the recorder has moved on.
    void  SetInputJournal   (InputJournal * journal)     { m_inputJournal = journal; }
    void  SetHostInputGate  (const HostInputGate * gate) { m_inputGate = gate; }
    bool  ApplyInput        (const InputRecord & record);

    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('C', 'A', 'S', 'S');
    static constexpr uint16_t  kStateVersion = 1;

    // The debugger's device log: each change of the output, and of the input as
    // the program reads it, goes to `sink`, or nowhere when it is null.
    void  SetCommEventSink         (ICommEventSink * sink) { m_commSink = sink; }

    void  ToggleOutput             ();
    bool  ReadInputLevel           ();

    // The input level and the floating-bus byte for the debugger's peek,
    // with the tape not advanced and no input journaled; the output
    // toggle's peek is the floating bus, which its read returns.
    bool  PeekInputLevel           () const;
    Byte  PeekInputOverFloatingBus () const;
    bool  TryPeekIo                (Word address, Byte & value) override;
    Byte  ReadInputOverFloatingBus ();
    bool  GetOutputLevel           () const { return m_outputLevel; }

    //  The output's toggles since power-up, for the Cassette panel.
    uint64_t  GetToggleCount       () const { return m_toggleCount; }

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    static constexpr Word  kFirstOutputAddress = 0xC020;
    static constexpr Word  kLastOutputAddress  = 0xC02F;
    static constexpr Word  kInputAddress       = 0xC060;
    static constexpr Word  kInputMirrorAddress = 0xC068;
    static constexpr Byte  kInputBit           = 0x80;

private:
    uint64_t  GetCycle () const;
    void      Emit     (IoEventKind kind, Word address, bool level);

    MemoryBus        * m_bus         = nullptr;
    const uint64_t   * m_cycleSource = nullptr;
    ITapeDeckPort    * m_deck        = nullptr;
    bool               m_outputLevel = false;
    uint64_t           m_toggleCount = 0;

    InputJournal          * m_inputJournal = nullptr;
    const HostInputGate   * m_inputGate    = nullptr;
    ICommEventSink        * m_commSink     = nullptr;
    bool                    m_readLevel    = false;      // the level the last read of the input returned
};
