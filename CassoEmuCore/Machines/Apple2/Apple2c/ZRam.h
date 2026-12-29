#pragma once

#include "Pch.h"

#include "Core/MemoryBus.h"
#include "Machines/Apple2/Common/Z80Card.h"

class Apple2eMmu;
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
//  The control page and the Z80's rate are not in either manual. Both were
//  measured on a Z-RAM II in a //c. On that board NOP takes 2 Apple cycles,
//  LD A,(HL) 3 and ADD HL,HL 5, which is a third of the Apple's 7 MHz signal,
//  2.386 MHz, with each instruction starting on an Apple cycle. An Ultra 3
//  hasn't been measured, so it has the same constants.
//
////////////////////////////////////////////////////////////////////////////////

class ZRam : public IIoAccessObserver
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

    static constexpr int        kControlSlot = 7;    // $C700
    static constexpr Z80Rate    kZ80Rate     = { 7, 3, true };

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

    // Null for a model with no clock.
    Oki6242                      * GetClock           () { return m_clock.get(); }

    // Null for a model with no Z80.
    Z80Card                      * GetZ80Card         () { return m_z80.get(); }

private:
    Model                          m_model    = Model::kNone;
    int                            m_memoryKB = 0;
    MemoryBus                    & m_bus;
    Apple2eMmu                   & m_mmu;
    std::unique_ptr<Oki6242>       m_clock;
    std::unique_ptr<Z80Card>       m_z80;
};
