#pragma once

#include "Pch.h"

#include "Core/ICpuClockScaler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FpiClock
//
//  The IIgs's CPU clock, which its Fast Processor Interface chip controls. The
//  CPU runs at 2.8 MHz, and slows to the 1 MHz clock of the Mega II side for
//  each access there. The speed register is at $C036:
//
//      bit 7       1 for 2.8 MHz, 0 for 1 MHz
//      bit 4       shadowing in all banks: stored only
//      bits 0-3    the disk motor detectors for slots 4 to 7
//
//  With a slot's detector on, an access to its motor-on address, $C0n9, sets
//  1 MHz until an access to its motor-off address, $C0n8. A detector that is
//  off ignores both. Turning a detector off ends the slowdown it started,
//  which Apple's manual doesn't cover.
//
//  At 2.8 MHz an instruction's cycles have three costs:
//
//    - an access to $C000-$CFFF takes one machine cycle, except the FPI's
//      registers at $C035-$C037 and the interrupt ROM at $C071-$C07F;
//    - another cycle of an instruction in RAM takes 8% more than a 2.8 MHz
//      cycle, for memory refresh;
//    - another cycle of an instruction in ROM takes a 2.8 MHz cycle.
//
//  At 1 MHz each takes one machine cycle.
//
//  A reset clears the register, and the IIgs's ROM then sets the speed. A
//  machine without that ROM passes the value the ROM would set.
//
//  Not emulated: accesses to banks $E0 and $E1 and writes to shadowed video
//  memory, which are on the Mega II side too, and the part of a cycle an
//  access waits for the Mega II's clock.
//
//  Written from the Apple IIGS Hardware Reference, chapter 3.
//
////////////////////////////////////////////////////////////////////////////////

class FpiClock : public ICpuClockScaler
{
public:
    static constexpr uint32_t  kFastHz        = 2'800'000;
    static constexpr Word      kSpeedRegister = 0xC036;
    static constexpr Byte      kFastBit       = 0x80;
    static constexpr Byte      kDetectorBits  = 0x0F;
    static constexpr Byte      kSlot6Detector = 0x04;

    //  Whether an instruction at `address` runs from ROM.
    using RomQuery = std::function<bool (Word address)>;

    //  `instructionStart` is the address of the instruction being run.
    FpiClock (const Word * instructionStart, uint32_t busHz, Byte resetValue, RomQuery isRom);

    //  IIoAccessObserver
    bool  OnIoAccess        (Word address, bool isWrite, Byte value, Byte & outValue) override;
    bool  IsSlotRomObserved () const override { return true; }

    //  ICpuClockScaler
    Byte                    Scale             (Byte cpuCycles) override;
    void                    Reset             () override;
    AcceleratorSpeedSample  TakeSpeedSample   () override { return std::exchange (m_sample, {}); }
    SlowdownReason          GetSlowdownReason () const override;
    bool                    IsFast            () const override { return (m_register & kFastBit) != 0 && m_motors == 0; }

    Byte  GetSpeedRegister () const { return m_register; }

    //  IMachineState: the speed register, the detectors that slowed the
    //  machine, and the fraction of a cycle left over.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('F', 'P', 'I', 'C');
    static constexpr uint16_t  kStateVersion = 1;

private:
    //  A 2.8 MHz cycle lasts 92 of these units in ROM and 100 in RAM, where
    //  refresh takes 8% of the time.
    static constexpr uint64_t  kRomUnits = 92;
    static constexpr uint64_t  kRamUnits = 100;

    void  WatchMotors (Word address);

    static bool  IsOnFastSide (Word address);

    const Word  * m_instructionStart = nullptr;
    uint32_t      m_busHz            = 0;
    Byte          m_resetValue       = 0;
    RomQuery      m_isRom;

    Byte          m_register         = 0;
    Byte          m_motors           = 0;   // the detectors slowing the machine, by their register bits
    int           m_slowAccesses     = 0;   // since the last Scale
    uint64_t      m_remainder        = 0;

    AcceleratorSpeedSample  m_sample;
};
