#pragma once

#include "Pch.h"

#include "Core/MemoryDevice.h"
#include "Core/IInterruptController.h"
#include "Core/IMachineState.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Devices/Via6522.h"
#include "Devices/Ay8910.h"
#include "Devices/Ssi263.h"
#include "Machines/Apple2/Common/MockingboardAudioSource.h"
#include "Machines/Apple2/Common/Ssi263AudioSource.h"

class MemoryBus;

struct DeviceConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  MockingboardCard
//
//  Sweet Micro Systems Mockingboard A/C: two 6522 VIAs, each wired to one
//  AY-3-8913 PSG, occupying a slot's $Cn00 I/O-select page. Within the
//  page, address bit 7 selects the VIA (0 -> VIA #1 / PSG #1 at $Cn00,
//  1 -> VIA #2 / PSG #2 at $Cn80); the low four address bits select the
//  VIA register, so the register file mirrors every 16 bytes.
//
//  Each VIA drives its PSG over the standard bus wiring: port A is the
//  8-bit AY data bus, and port B's low three bits are the control lines
//  BC1 (PB0), BDIR (PB1), and active-low RESET (PB2). After every register
//  write the card re-evaluates those lines and, on the edge into an active
//  state, latches an address / writes data / reads data on the PSG.
//
//  Timer 1 in continuous mode is the interrupt source Mockingboard music
//  players use for tempo; both VIAs register their IRQ with the shared
//  interrupt controller. Each PSG feeds a MockingboardAudioSource (PSG #1
//  hard-left, PSG #2 hard-right) that the host registers with its audio
//  mixer.
//
//  The card comes in two variants matching the product line. The
//  Mockingboard A is the sound half above with two EMPTY speech sockets;
//  the Mockingboard C is the A with one SSI 263A installed. Address bit 6
//  alone selects that chip, so it is written at $Cn40-$Cn7F and
//  $CnC0-$CnFF.
//
//  The board's VIAs see none of A4-A6, so the speech chip is a TAP, not a
//  replacement: a write in the speech range goes to BOTH the chip and the
//  VIA mirror (verified against real hardware). A read there returns the
//  VIA register alone, because the chip is decoded for writes only. The
//  range of an empty socket is the same as on the A, which is also what
//  real hardware does.
//
//  The chip's A/R request output is wired to VIA #2's CA1, so speech
//  software takes its ready interrupt through the same VIA IFR/IER path
//  the timers use. A/R is active low: request asserted pulls the line
//  down, and PCR bit 0 = 0 (falling edge) is the setting real drivers use.
//
//  With a CPU cycle source attached, the VIAs and the speech chip are advanced
//  to the cycle of each register access rather than to the end of the last
//  instruction, so software that reads a timer gets the count at that cycle.
//
////////////////////////////////////////////////////////////////////////////////

enum class MockingboardVariant
{
    SoundOnly,      // Mockingboard A: two empty speech sockets
    SoundSpeech,    // Mockingboard C: SSI 263A installed in socket 1
};

class MockingboardCard : public MemoryDevice, public IDiagnosticsProvider, public IMachineState
{
public:
    static constexpr int     kViaCount   = 2;
    static constexpr Word    kIoBase     = 0xC000;
    static constexpr Word    kSlotStride = 0x100;
    static constexpr Word    kPageSize   = 0x100;

    // Address bit 7 selects the second VIA/PSG within the slot page.
    static constexpr Word    kVia2Select = 0x80;

    // AY control lines on VIA port B.
    static constexpr Byte  kAyBc1         = 0x01;   // PB0
    static constexpr Byte  kAyBdir        = 0x02;   // PB1
    static constexpr Byte  kAyResetLow    = 0x04;   // PB2, active low
    static constexpr Byte  kAyControlMask = kAyBdir | kAyBc1;

    // The address bit that selects the populated speech socket. It is the
    // only bit in the decode, so the chip is at $Cn40-$Cn7F and
    // $CnC0-$CnFF.
    static constexpr Word    kSpeechSelect = 0x40;

    explicit MockingboardCard (int slot,
                               MockingboardVariant variant = MockingboardVariant::SoundOnly);

    // MemoryDevice
    Byte    Read       (Word address) override;
    bool    TryPeekIo  (Word address, Byte & value) override;
    void    Write      (Word address, Byte value) override;
    Word    GetStart   () const override { return m_base; }
    Word    GetEnd     () const override { return static_cast<Word> (m_base + kPageSize - 1); }
    void    Reset      () override;
    void    SoftReset  () override;
    void    PowerCycle (Prng & prng) override;

    // Advance both VIA timers and the voice chip (fires timer IRQs): to the
    // CPU's total cycle count when a cycle source is attached, and by `cycles`
    // phi2 clocks otherwise.
    void    Tick       (uint32_t cycles);

    // Attach the cycle of the CPU's current bus access and its total cycle
    // count. Pass both, or nullptr for both to detach.
    void    SetCpuCycleSource (const uint64_t * busCycle, const uint64_t * totalCycles);

    // Register both VIAs' IRQ sources with the shared controller.
    HRESULT AttachInterruptController (IInterruptController * ic);

    // Set the host audio sample rate on both PSGs.
    void    SetSampleRate (uint32_t sampleRate);

    int                        GetSlot        () const { return m_slot; }
    MockingboardVariant        GetVariant     () const { return m_variant; }
    Via6522                  & GetVia         (int index) { return m_via[index]; }
    Ay8910                   & GetPsg         (int index) { return m_psg[index]; }
    Byte                       GetLastControl (int index) const { return m_lastControl[index]; }
    MockingboardAudioSource  * GetAudioSource (int index) { return &m_audioSource[index]; }

    // The installed voice chip, or nullptr on the sound-only variant.
    Ssi263 *  GetSpeech () { return m_speech.get(); }

    // Whether a write at this offset in the card's page is also a write to the chip.
    bool      IsInstalledSpeech (Word offset) const;

    // Center-panned speech source; silent whenever the chip is absent or idle.
    Ssi263AudioSource *  GetSpeechAudioSource () { return &m_speechSource; }

    static unique_ptr<MemoryDevice> Create       (const DeviceConfig & config, MemoryBus & bus);
    static unique_ptr<MemoryDevice> CreateSpeech (const DeviceConfig & config, MemoryBus & bus);

    // The channel a mute applies to: 0 to 5 for the AYs' channels, in order, and
    // kSpeechMuteChannel for the speech chip. Nothing for one the card lacks.
    static constexpr int  kSpeechMuteChannel = 6;
    void    SetSoundMuted (int channel, bool isMuted);

    // The Mockingboard panel: each 6522, each AY and the speech chip as rows,
    // and the sound board its graphic draws.
    // The main card's id and title have no slot; a second card's have its slot.
    std::string  GetDiagnosticsId    () const override { return m_isSecondCard ? std::format ("mockingboard-{}", m_slot) : "mockingboard"; }
    std::string  GetDiagnosticsTitle () const override { return m_isSecondCard ? std::format ("Mockingboard, slot {}", m_slot) : "Mockingboard"; }
    void         SetIsSecondCard     (bool isSecond)     { m_isSecondCard = isSecond; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    // IMachineState: each VIA's last PSG control lines, then both VIAs, both
    // PSGs and the voice chip as nested sections. Whether a voice chip is
    // installed is wiring, saved only to check that the card loading the state
    // is the same variant. The audio sources have host output, not state. The
    // count of cycles applied to the chips is last, from version 2 on.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('M', 'O', 'C', 'K');
    static constexpr uint16_t  kStateVersion = 2;

private:
    void    SyncPsg            (int index);
    void    SyncPortAInput     (int index);
    void    SyncSpeechRequest  ();
    bool    HasCycleSource     () const { return m_busCycle != nullptr && m_totalCycles != nullptr; }
    void    AdvanceChips       (uint32_t cycles);
    void    SyncToCycle        (uint64_t target);

    // An access is at most one instruction past the total cycle count, so a
    // synced count further ahead of it than this means the count was zeroed.
    static constexpr uint64_t  kMaxCyclesAhead = 16;

    static std::string  GetBusState (Byte portB);

    int                  m_slot         = 0;
    bool                 m_isSecondCard = false;
    Word                 m_base         = 0;
    MockingboardVariant  m_variant      = MockingboardVariant::SoundOnly;

    unique_ptr<Ssi263>    m_speech;
    Ssi263AudioSource     m_speechSource;

    Via6522                    m_via[kViaCount];
    Ay8910                     m_psg[kViaCount];
    MockingboardAudioSource    m_audioSource[kViaCount];

protected:
    // Last control-line state (BDIR|BC1) seen on each VIA, for edge
    // detection of PSG bus operations.
    Byte     m_lastControl[kViaCount] = { 0, 0 };

    // The CPU's cycle counters, and the cycles already applied to the chips.
    const uint64_t *  m_busCycle     = nullptr;
    const uint64_t *  m_totalCycles  = nullptr;
    uint64_t          m_syncedCycles = 0;
};
