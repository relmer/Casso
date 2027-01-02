#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"

class Apple2eMmu;
class MemoryBus;

struct DeviceConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  RamWorksCard
//
//  Applied Engineering's RamWorks III, a memory board for the //e's auxiliary
//  slot. It replaces the extended 80-column card, and its 64 KB banks take turns
//  as the //e's auxiliary memory. A write to $C073 selects the bank.
//
//  The MMU has the banks, the selected bank and the register, since it routes
//  every access to auxiliary memory. This class has the size, the bank numbers
//  of each size, and the board's section of a saved state.
//
//  The bank numbers and the register are from the RamWorks III and RamWorks basic
//  User's Manual, v1.41, chapter 6.
//
////////////////////////////////////////////////////////////////////////////////

class RamWorksCard : public MemoryDevice, public IMachineState
{
public:
    static constexpr int   kMinMemoryKB     = 256;
    static constexpr int   kDefaultMemoryKB = 1024;
    static constexpr int   kBankKB          = 64;
    static constexpr Word  kBankRegister    = 0xC073;

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    // The sizes the board can have, smallest first. Each includes bank 0.
    static std::span<const int>  GetMemorySizes   ();

    // The largest size that isn't above `memoryKB`, or the smallest size. 0 is a
    // machine document with no size, and returns the default.
    static int                   GetNearestSizeKB (int memoryKB);

    // "512 KB", "1.5 MB" or "3 MB".
    static std::wstring          GetSizeText      (int memoryKB);

    // The bank numbers of a board of this size, in ascending order, from 0.
    static std::vector<Byte>     GetBankNumbers   (int memoryKB);

    // Adds the board's banks to the MMU and turns the bank register on.
    void  Connect     (Apple2eMmu & mmu, int memoryKB);
    int   GetMemoryKB () const { return m_memoryKB; }

    // MemoryDevice. The board isn't on the bus: Apple2eSoftSwitchBank decodes
    // the register, and the MMU's power cycle fills the banks.
    Byte  Read     (Word address) override              { (void) address; return 0; }
    void  Write    (Word address, Byte value) override  { (void) address; (void) value; }
    Word  GetStart () const override                    { return kBankRegister; }
    Word  GetEnd   () const override                    { return kBankRegister; }
    void  Reset    () override                          { }

    // IMachineState: the size, the selected bank and every bank but bank 0,
    // which is in the MMU's section. A state saved with another size doesn't
    // load.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('R', 'W', 'K', 'S');
    static constexpr uint16_t  kStateVersion = 1;

private:
    Apple2eMmu  * m_mmu      = nullptr;
    int           m_memoryKB = 0;
};
