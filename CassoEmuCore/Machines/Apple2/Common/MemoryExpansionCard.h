#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/RamPages.h"
#include "Machines/Apple2/Common/IExpansionRomCard.h"
#include "Machines/Apple2/Common/MemoryExpansionFirmware.h"
#include "Machines/Apple2/Common/SlotRomPage.h"

class MemoryBus;

struct DeviceConfig;
struct DiagnosticsGroup;
struct DiagnosticsIoRegister;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionCard
//
//  Apple's memory expansion card, and the memory expansion built into the
//  //c. Its registers are from Apple's Memory Expansion Card technical note
//  and the AE RamFactor manual. As a memory device it decodes the slot's
//  16-byte I/O window at $C080 + slot*16:
//
//      +0  +1  +2   the address: low, middle and high byte
//      +3           the byte at the address; an access adds 1 to the address
//
//  The address counters ripple. When bit 7 of the low or middle byte goes
//  from 1 to 0, on an increment or a write, the next byte up increments.
//  With 1 MB or less the card has a 20-bit address, and the high byte's top
//  four bits read as 1s.
//
//  A slot card's registers are off after a reset until an access to its
//  $Cn00-$CnFF page, which also selects its expansion ROM. The //c's are
//  always on, and the //c's ROM has the firmware.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryExpansionCard : public MemoryDevice, public IExpansionRomCard, public IMachineState
{
public:
    enum class Form
    {
        SlotCard,
        BuiltIn,
    };

    static constexpr int   kMinMemoryKB      = 256;
    static constexpr int   kDefaultMemoryKB  = 1024;
    static constexpr int   kMaxBuiltInKB     = 1024;
    static constexpr int   kApple2cSlot      = 4;
    static constexpr Word  kSlotIoBase       = 0xC080;
    static constexpr Word  kSlotIoStride     = 0x10;
    static constexpr Word  kSlotIoSize       = 0x10;
    static constexpr Word  kAddressLow       = 0x0;
    static constexpr Word  kAddressMiddle    = 0x1;
    static constexpr Word  kAddressHigh      = 0x2;
    static constexpr Word  kData             = 0x3;

    // The pages of memory in one chunk of a keyframe's save.
    static constexpr size_t  kRamChunkPages  = 64;

    MemoryExpansionCard (int slot, Form form, MemoryBus & bus);

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    // The sizes a card of this form can have, smallest first.
    static std::span<const int>  GetMemorySizes   (Form form);

    // The largest size that isn't above `memoryKB`, or the smallest size.
    static int                   GetNearestSizeKB (Form form, int memoryKB);

    // "512 KB" or "4 MB".
    static std::wstring          GetSizeText      (int memoryKB);

    // Replaces the memory, and builds a slot card's firmware for the size.
    HRESULT  SetMemory   (int memoryKB, std::string & outErrors);
    int      GetMemoryKB () const { return static_cast<int> (m_ram.size() / 1024); }

    // MemoryDevice: the I/O window.
    Byte    Read       (Word address) override;
    void    Write      (Word address, Byte value) override;
    bool    TryPeekIo  (Word address, Byte & value) override;
    Word    GetStart   () const override { return m_ioStart; }
    Word    GetEnd     () const override { return m_ioEnd; }
    void    Reset      () override;
    void    SoftReset  () override;
    void    PowerCycle (Prng & prng) override;

    // IExpansionRomCard
    Byte    OnSlotPageAccess       (Word address, bool isWrite, Byte value) override;
    Byte    PeekSlotPage           (Word address) const override;
    bool    IsExpansionRomSelected () const override { return m_isExpansionSelected; }
    Byte    ReadExpansionRom       (Word address) override       { return m_firmware.GetRomByte (address); }
    Byte    PeekExpansionRom       (Word address) const override { return m_firmware.GetRomByte (address); }
    void    DeselectExpansionRom   () override { m_isExpansionSelected = false; }
    int     GetSlot                () const override { return m_slot; }

    SlotRomPage  &  GetSlotPage () { return m_slotPage; }

    // The size, the address and the byte there, for the debugger's panel, and
    // the four registers for its tips.
    void  AddDiagnostics          (DiagnosticsGroup & group) const;
    void  AddRegisterDescriptions (std::vector<DiagnosticsIoRegister> & registers, const std::string & owner) const;

    // IMachineState: the memory, the address, and whether the registers and
    // the expansion ROM are selected. A state saved with another memory size
    // doesn't load.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('M', 'E', 'X', 'P');
    static constexpr uint16_t  kStateVersion = 1;

private:
    static constexpr size_t  kAddressBytes = 3;

    Byte      PeekRegister   (Word offset) const;
    void      SetAddressByte (size_t index, Byte value);
    uint32_t  GetAddress     () const;
    bool      HasHighNibble  () const;

    int                              m_slot                = 0;
    Form                             m_form                = Form::SlotCard;
    MemoryBus                      & m_bus;
    Word                             m_ioStart             = 0;
    Word                             m_ioEnd               = 0;
    SlotRomPage                      m_slotPage;
    MemoryExpansionFirmware          m_firmware;
    std::vector<Byte>                m_ram;
    RamPages                         m_ramPages;                         // marks the memory's written pages; see RamPages
    std::array<Byte, kAddressBytes>  m_address             = {};
    bool                             m_isEnabled           = false;
    bool                             m_isExpansionSelected = false;
};
