#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryBus.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Machines/Apple2/Common/HostTimeInput.h"
#include "Machines/Apple2/Common/Z80Card.h"

class Apple2eMmu;
class ICommEventSink;
class Oki6242;





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam
//
//  An Applied Engineering Z-RAM, a board that fits between the //c's logic board
//  and its processor and MMU. Every model has memory, and some also have a Z80
//  for CP/M or a clock.
//
//  The board is connected to the processor's address lines, so a write to an
//  address where the //c has ROM also goes to the board. A write to the control
//  page starts or stops its Z80, and a read there returns the firmware.
//
//  A write to $C073 selects the 64 KB bank that the //c's auxiliary memory
//  switches use. The //c's paddle timers start on the same write, so the
//  access also goes to its device.
//
//  The clock's registers are the low four bits of $C060-$C06F. The other bits
//  of a read are the //c's, with a button in bit 7 at some of the addresses.
//
//  The control page and the Z80's timing are not in either manual. Both were
//  measured on a Z-RAM II in a //c, by the programs in Apple2/Demos/ZRam. On
//  that board an instruction takes half as many Apple cycles as its T-states,
//  rounded down: NOP (4) takes 2, LD A,(HL) (7) 3, and INC (IY+d) (23) 11. An
//  Ultra 3 hasn't been measured, so it has the same constants.
//
//  The clock's time comes from the host through HostTimeInput, so a replay
//  reads the times that the live run did.
//
////////////////////////////////////////////////////////////////////////////////

class ZRam : public IIoAccessObserver, public IMachineState, public IDiagnosticsProvider
{
public:
    // Saved in the machine document as these numbers.
    enum class Model
    {
        kNone   = 0,
        kUltra1 = 1,
        kUltra2 = 2,
        kUltra3 = 3,
        kZRam2  = 4,
    };

    static constexpr int    kControlSlot = 7;    // $C700

    ZRam (Model model, int memoryKB, MemoryBus & bus, Apple2eMmu & mmu);
    ~ZRam() override;

    bool                           OnIoAccess         (Word address, bool isWrite, Byte value, Byte & outValue) override;

    // kNone for a number that isn't a model.
    static Model                   GetModelFromNumber (int number);

    // The sizes the board was sold in, smallest first.
    static std::span<const int>    GetMemorySizes     (Model model);
    static int                     GetNearestSizeKB   (Model model, int memoryKB);

    // The board's bank numbers with 256K chips. Bank 0 is the //c's memory.
    static std::vector<Byte>       GetBankNumbers     (Model model, int memoryKB);

    static bool                    HasZ80             (Model model) { return model == Model::kUltra3 || model == Model::kZRam2; }

    Model                          GetModel           () const { return m_model; }
    int                            GetMemoryKB        () const { return m_memoryKB; }

    static bool                    HasClock           (Model model) { return model == Model::kUltra2 || model == Model::kUltra3; }

    // Clears the clock's HOLD bit. The time isn't lost.
    void                           PowerCycle         ();

    void                           SetTimeSource      (HostTimeInput::TimeSource timeSource) { m_hostTime.SetTimeSource    (std::move (timeSource)); }
    void                           SetInputJournal    (InputJournal * journal)               { m_hostTime.SetInputJournal  (journal); }
    void                           SetHostInputGate   (const HostInputGate * gate)           { m_hostTime.SetHostInputGate (gate); }
    bool                           ApplyInput         (const InputRecord & record)           { return m_hostTime.ApplyInput (record); }

    // The debugger's device log, or null. An access that reads the time is
    // logged with the host's time.
    void                           SetCommEventSink   (ICommEventSink * sink) { m_commSink = sink; }

    // IMachineState: the memory, the selected bank, the clock, and the Z80. The
    // board must be the model and size that the state was saved with.
    HRESULT                        SaveState          (StateWriter & writer) const override;
    HRESULT                        LoadState          (StateReader & reader) override;

    static constexpr uint32_t      kStateTag     = IMachineState::MakeTag ('Z', 'R', 'A', 'M');
    static constexpr uint16_t      kStateVersion = 1;

    // IDiagnosticsProvider: the memory and its bank register, and the Z80 and
    // the clock of a model that has them.
    std::string                    GetDiagnosticsId    () const override { return "z-ram"; }
    std::string                    GetDiagnosticsTitle () const override { return "Z-RAM"; }
    void                           GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;
    void                           AddIoRegisters      (std::vector<DiagnosticsIoRegister> & registers) const override;

    // Null for a model with no clock.
    Oki6242                      * GetClock           () { return m_clock.get(); }

    // Null for a model with no Z80.
    Z80Card                      * GetZ80Card         () { return m_z80.get(); }

private:
    static const char            * GetModelName       (Model model);
    HostTime                       ReadHostTime       ();
    void                           LogClockRead       (Word address);

    Model                          m_model    = Model::kNone;
    int                            m_memoryKB = 0;
    MemoryBus                    & m_bus;
    Apple2eMmu                   & m_mmu;
    HostTimeInput                  m_hostTime;
    std::optional<HostTime>        m_timeRead;       // by the access in progress
    ICommEventSink               * m_commSink = nullptr;
    std::unique_ptr<Oki6242>       m_clock;
    std::unique_ptr<Z80Card>       m_z80;
};
