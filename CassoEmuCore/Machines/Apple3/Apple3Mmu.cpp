#include "Pch.h"

#include "Apple3Mmu.h"
#include "IApple3AccessListener.h"
#include "Core/DramPowerOnPattern.h"
#include "Core/MemoryBus.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Debugger/IRegisterChangeSink.h"
#include "Prng.h"





static constexpr Word    s_kZeroPagePort          = 0xFFD0;
static constexpr Word    s_kEnvironmentPort       = 0xFFDF;
static constexpr Word    s_kBankPort              = 0xFFEF;
static constexpr int     s_kPageShift             = 8;
static constexpr Word    s_kPageMask              = 0xFF00;
static constexpr Word    s_kOffsetMask            = 0x00FF;
static constexpr Byte    s_kFirstBankPage         = 0x20;
static constexpr Byte    s_kFirstHighSystem       = 0xA0;
static constexpr Word    s_kFirstBankAddress      = 0x2000;
static constexpr Word    s_kFirstHighAddress      = 0xA000;
static constexpr Word    s_kHighSystemOffset      = 0x8000;
static constexpr Byte    s_kStackPage             = 0x01;
static constexpr Byte    s_kStackPageXor          = 0x01;
static constexpr Byte    s_kFirstIoPage           = 0xC0;
static constexpr Byte    s_kLastIoPage            = 0xCF;
static constexpr Byte    s_kFirstRamOnlyPage      = 0xC5;
static constexpr Byte    s_kLastRamOnlyPage       = 0xC7;
static constexpr Byte    s_kFirstRomPage          = 0xF0;
static constexpr Byte    s_kTopPage               = 0xFF;
static constexpr Word    s_kRomBase               = 0xF000;
static constexpr Word    s_kFirstRamUnderRom      = 0xFFC0;
static constexpr Word    s_kLastRamUnderRom       = 0xFFCF;
static constexpr Byte    s_kFirstExtendedZp       = 0x18;
static constexpr Byte    s_kLastExtendedZp        = 0x1F;
static constexpr Byte    s_kExtensionPageXor      = 0x0C;
static constexpr Byte    s_kExtensionEnable       = 0x80;
static constexpr Byte    s_kExtensionBits         = 0x8F;
static constexpr Byte    s_kExtensionBankBits     = 0x0F;
static constexpr Byte    s_kSystemArrangement     = 0x8F;
static constexpr Byte    s_kBankBits              = 0x0F;
static constexpr Word    s_kFirstExtendedAddress  = 0x0100;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Mmu
//
////////////////////////////////////////////////////////////////////////////////

Apple3Mmu::Apple3Mmu()
{
    m_absentRead.fill (0xFF);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~Apple3Mmu
//
////////////////////////////////////////////////////////////////////////////////

Apple3Mmu::~Apple3Mmu() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  Initialize
//
//  Allocates the RAM, takes a copy of the ROM, registers the RAM with the bus
//  for history's written-page tracking and publishes the power-on map: every
//  register zero, so the alternate stack, no ROM and no I/O, until the VIAs
//  set the registers.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3Mmu::Initialize (MemoryBus * bus, size_t ramBytes, const std::vector<Byte> & rom)
{
    HRESULT  hr          = S_OK;
    bool     isKnownSize = ramBytes == kRam128K || ramBytes == kRam256K;
    size_t   romBytes    = rom.size();



    CBRAEx (bus != nullptr,          E_INVALIDARG);
    CBRAEx (isKnownSize,             E_INVALIDARG);
    CBRAEx (romBytes == kRomBytes,   E_INVALIDARG);

    m_bus           = bus;
    m_ram           = std::vector<Byte> (ramBytes, 0);
    m_rom           = rom;
    m_physicalBanks = ramBytes / kBankBytes;

    m_ramPages.Attach (m_bus, m_ram.data(), m_ram.size());
    m_ramPages.MarkAllWritten();

    Remap();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetEnvironment
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::SetEnvironment (Byte value)
{
    Byte  previous = m_environment;



    if (value != previous)
    {
        m_environment = value;
        Remap();
        NoteRegisterChange (ChangedRegister::Environment, previous, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetZeroPage
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::SetZeroPage (Byte value)
{
    Byte  previous = m_zeroPage;



    if (value != previous)
    {
        m_zeroPage = value;
        Remap();
        NoteRegisterChange (ChangedRegister::ZeroPage, previous, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetBank
//
//  The bank register's low four bits. Bit 3 is not connected on Apple's
//  board; the bank wrapping produces the same bank either way.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::SetBank (Byte value)
{
    Byte  bank     = (Byte) (value & s_kBankBits);
    Byte  previous = m_bank;



    if (bank != m_bank)
    {
        m_bank = bank;
        Remap();
        NoteRegisterChange (ChangedRegister::Bank, previous, bank);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteRegisterChange
//
//  Calls the debugger's listener, while there is one, on a change of the
//  environment, bank or zero page register, and adds the change to the
//  memory log.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::NoteRegisterChange (ChangedRegister reg, Byte previous, Byte value)
{
    IoEvent  event;



    if (m_registerSink != nullptr)
    {
        m_registerSink->OnRegisterChange (reg, previous, value);
    }

    if (m_commSink != nullptr)
    {
        event.kind    = IoEventKind::Apple3Register;
        event.address = (reg == ChangedRegister::Environment) ? s_kEnvironmentPort
                      : (reg == ChangedRegister::ZeroPage)    ? s_kZeroPagePort
                      :                                         s_kBankPort;
        event.chip    = static_cast<Byte> (reg);
        event.reg     = previous;
        event.value   = value;

        m_commSink->OnCommEvent (event, {});
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetLockout
//
//  The Apple II lockout removes the VIAs from $FFD0-$FFEF, so a write there
//  can't change the three registers, and a read returns the RAM under them.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::SetLockout (bool isLockedOut)
{
    m_isLockedOut = isLockedOut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekPhysical
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Mmu::PeekPhysical (size_t bank, Word offset) const
{
    size_t  index = (bank * kBankBytes) + (offset % kBankBytes);



    return (index < m_ram.size()) ? m_ram[index] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekSystem
//
//  The system bank's byte at a system address in $0000-$1FFF or
//  $A000-$FFFF; the RAM, never the ROM or a device.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Mmu::PeekSystem (Word address) const
{
    Word  offset = (address < s_kFirstHighAddress) ? address : (Word) (address - s_kHighSystemOffset);



    return PeekPhysical (m_physicalBanks - 1, offset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PokeSystem
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::PokeSystem (Word address, Byte value)
{
    *GetSystemBankCell (address) = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDebugCell
//
//  A bank is valid on $2000-$9FFF, the system bank outside it, and the ROM
//  on $F000-$FFFF, whatever the registers select.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple3Mmu::GetDebugCell (const DebugAddress & address)
{
    Word  where    = address.GetAddress();
    bool  isBanked = address.IsInBankedRegion();



    switch (address.GetSpace())
    {
    case DebugAddressSpace::Bank:
        return isBanked ? GetBankCell (address.GetBank(), (Word) (where - s_kFirstBankAddress)) : nullptr;

    case DebugAddressSpace::System:
        return isBanked ? nullptr : GetSystemBankCell (where);

    case DebugAddressSpace::Rom:
        return (where >= s_kRomBase) ? &m_rom[(size_t) (where - s_kRomBase)] : nullptr;

    default:
        return nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveAddress
//
//  Follows the read map: the ROM where it is selected, page $00 and the
//  stack from the zero page register, the switched region from the bank
//  register, and the system bank elsewhere. During an extended access, the
//  page it remaps resolves to the bank pair, so a data breakpoint in a bank
//  sees the access.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress Apple3Mmu::ResolveAddress (Word address) const
{
    int   page           = address >> s_kPageShift;
    Word  offset         = (Word) (address & s_kOffsetMask);
    bool  isRomSelected  = (m_environment & kEnvRomSelect) != 0;
    bool  isPrimaryStack = (m_environment & kEnvPrimaryStack) != 0;
    bool  isRamUnderRom  = address >= s_kFirstRamUnderRom && address <= s_kLastRamUnderRom;
    Word  systemAddress  = address;



    if (page == m_extendedPage)
    {
        return GetExtendedAddress (m_extension, address);
    }

    if (IsIoPage (page) || IsViaAddress (address))
    {
        return DebugAddress (address);
    }

    if (isRomSelected && page >= s_kFirstRomPage && !isRamUnderRom)
    {
        return DebugAddress::MakeRom (address);
    }

    if (page == 0)
    {
        systemAddress = (Word) ((m_zeroPage << s_kPageShift) | offset);
    }
    else if (page == s_kStackPage && !isPrimaryStack)
    {
        systemAddress = (Word) (((m_zeroPage ^ s_kStackPageXor) << s_kPageShift) | offset);
    }

    if (systemAddress >= s_kFirstBankAddress && systemAddress < s_kFirstHighAddress)
    {
        return DebugAddress::MakeBank (m_bank, systemAddress);
    }

    return DebugAddress::MakeSystem (systemAddress);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveTraceAddress
//
//  ResolveAddress, in the plain values the CPU's trace stores.
//
////////////////////////////////////////////////////////////////////////////////

Word Apple3Mmu::ResolveTraceAddress (Word address, Byte & space, Byte & bank) const
{
    DebugAddress  resolved = ResolveAddress (address);



    space = (Byte) resolved.GetSpace();
    bank  = resolved.GetBank();

    return resolved.GetAddress();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsBankPresent
//
//  Banks 0 to 2 on 128K and 0 to 6 on 256K: the physical banks but the last,
//  which is the system bank. A bank past them has no RAM: it reads $FF, and
//  a write to it is discarded. Apple documents the result as undefined; the
//  Confidence Program's memory map reports 128K on a 128K machine only
//  when the absent banks do not answer as RAM.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Mmu::IsBankPresent (Byte bank) const
{
    return (size_t) bank + 1 < m_physicalBanks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSystemBankCell
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple3Mmu::GetSystemBankCell (Word address)
{
    size_t  base   = (m_physicalBanks - 1) * kBankBytes;
    Word    offset = (address < s_kFirstHighAddress) ? address : (Word) (address - s_kHighSystemOffset);



    return &m_ram[base + offset];
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBankCell
//
//  A cell of a switched bank by bank number and offset, or null for an
//  absent bank.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple3Mmu::GetBankCell (Byte bank, Word offset)
{
    return IsBankPresent (bank) ? &m_ram[(size_t) bank * kBankBytes + offset] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetExtendedCell
//
//  A cell of an extended access: the bank pair's RAM is consecutive, so an
//  address of $8000 or above is in bank n + 1, and past the last bank the
//  system bank. Null past the end of RAM.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple3Mmu::GetExtendedCell (Byte bank, Word offset)
{
    size_t  index = (size_t) bank * kBankBytes + offset;



    return (index < m_ram.size()) ? &m_ram[index] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSystemPage
//
//  A page of the system address space with the current bank switched in.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple3Mmu::GetSystemPage (Byte page)
{
    Word  address = (Word) (page << s_kPageShift);



    if (page < s_kFirstBankPage || page >= s_kFirstHighSystem)
    {
        return GetSystemBankCell (address);
    }

    return GetBankCell (m_bank, (Word) (address - s_kFirstBankAddress));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetReadCells / GetWriteCells
//
//  A page of the system address space, or for an absent bank the page that
//  reads $FF and the page whose writes are discarded.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple3Mmu::GetReadCells (Byte page)
{
    Byte  * cells = GetSystemPage (page);



    return (cells != nullptr) ? cells : m_absentRead.data();
}


Byte * Apple3Mmu::GetWriteCells (Byte page)
{
    Byte  * cells = GetSystemPage (page);



    return (cells != nullptr) ? cells : m_absentWrite.data();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetExtendedPage
//
//  The page of an extended access at an address, from the extension
//  byte's bank bits. $8F is the system bank with bank 0 switched in, the I/O
//  space and the VIAs replaced by the RAM under them.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple3Mmu::GetExtendedPage (Byte extension, Word address)
{
    Word  page = (Word) (address & s_kPageMask);



    if (extension != s_kSystemArrangement)
    {
        return GetExtendedCell ((Byte) (extension & s_kExtensionBankBits), page);
    }

    if (page >= s_kFirstBankAddress && page < s_kFirstHighAddress)
    {
        return GetBankCell (0, (Word) (page - s_kFirstBankAddress));
    }

    return GetSystemBankCell (page);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetExtendedAddress
//
//  The address an extended access goes to, as GetExtendedPage maps it: in
//  the bank pair's RAM an address of $8000 or above is in bank n + 1, and
//  the bank past the last switched bank is the system bank.
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress Apple3Mmu::GetExtendedAddress (Byte extension, Word address) const
{
    size_t  index  = ((size_t) (extension & s_kExtensionBankBits) * kBankBytes) + address;
    size_t  bank   = index / kBankBytes;
    Word    offset = (Word) (index % kBankBytes);



    if (extension == s_kSystemArrangement)
    {
        bool  isBanked = address >= s_kFirstBankAddress && address < s_kFirstHighAddress;



        return isBanked ? DebugAddress::MakeBank (0, address) : DebugAddress::MakeSystem (address);
    }

    if (bank + 1 == m_physicalBanks)
    {
        return DebugAddress::MakeSystem ((offset < s_kFirstBankAddress) ? offset : (Word) (offset + s_kHighSystemOffset));
    }

    return DebugAddress::MakeBank ((Byte) bank, (Word) (s_kFirstBankAddress + offset));
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsIoPage
//
//  Whether a page in $C000-$CFFF is in the I/O space: every one while I/O
//  is on, except $C500-$C7FF, which is always RAM.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Mmu::IsIoPage (int page) const
{
    bool  isIoRange  = page >= s_kFirstIoPage && page <= s_kLastIoPage;
    bool  isRamOnly  = page >= s_kFirstRamOnlyPage && page <= s_kLastRamOnlyPage;



    return isIoRange && !isRamOnly && (m_environment & kEnvIoEnable) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsViaAddress
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Mmu::IsViaAddress (Word address) const
{
    return !m_isLockedOut && address >= kViaFirst && address <= kViaLast;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadFloatingBus
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Mmu::ReadFloatingBus() const
{
    return (m_bus != nullptr) ? m_bus->GetFloatingBusValue() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Remap
//
//  Rebuilds both maps from the registers and publishes every page. An
//  extended access cannot be in progress: the registers change only through
//  the VIAs, and an extended access to their addresses accesses RAM.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::Remap()
{
    if (m_ram.empty())
    {
        return;
    }

    BuildReadMap();
    BuildWriteMap();

    for (int page = 0; page < kPageCount; page++)
    {
        PublishPage (page);
    }

    m_bus->NotifyBankingChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildReadMap
//
//  Zero page from the zero page register; the stack from page $01 or, with
//  the alternate stack, the page the zero page register XOR $01 selects;
//  the I/O pages and page $FF left null so their reads come to Read; the ROM
//  at $F000-$FEFF when it is selected.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::BuildReadMap()
{
    bool  isPrimaryStack = (m_environment & kEnvPrimaryStack) != 0;
    bool  isRomSelected  = (m_environment & kEnvRomSelect) != 0;
    Byte  stackPage      = isPrimaryStack ? s_kStackPage : (Byte) (m_zeroPage ^ s_kStackPageXor);



    for (int page = 0; page < kPageCount; page++)
    {
        m_readMap[(size_t) page] = GetReadCells ((Byte) page);

        if (IsIoPage (page) || page == s_kTopPage)
        {
            m_readMap[(size_t) page] = nullptr;
        }
        else if (isRomSelected && page >= s_kFirstRomPage)
        {
            m_readMap[(size_t) page] = &m_rom[(size_t) ((page << s_kPageShift) - s_kRomBase)];
        }
    }

    m_readMap[0]            = GetReadCells (m_zeroPage);
    m_readMap[s_kStackPage] = GetReadCells (stackPage);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildWriteMap
//
//  The RAM each page writes, the ROM's pages included: a write under the ROM
//  goes to the RAM beneath it. With write protection on, $C000-$FFFF has no
//  RAM to write.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::BuildWriteMap()
{
    bool  isProtected    = (m_environment & kEnvWriteProtect) != 0;
    bool  isPrimaryStack = (m_environment & kEnvPrimaryStack) != 0;



    for (int page = 0; page < kPageCount; page++)
    {
        bool  isBlocked = isProtected && page >= s_kFirstIoPage;



        m_writeMap[(size_t) page] = isBlocked ? nullptr : GetWriteCells ((Byte) page);
    }

    m_writeMap[0]            = GetWriteCells (m_zeroPage);
    m_writeMap[s_kStackPage] = GetWriteCells (isPrimaryStack ? s_kStackPage : (Byte) (m_zeroPage ^ s_kStackPageXor));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PublishPage
//
//  Puts a page's cells in the bus's tables. The bus sends every write at
//  $C000 and above here whatever the table contains, so for those pages the
//  table serves only reads.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::PublishPage (int page)
{
    m_bus->SetReadPage  (page, m_readMap[(size_t) page]);
    m_bus->SetWritePage (page, m_writeMap[(size_t) page]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  A read the page table does not serve: the I/O space, and page $FF, where
//  the VIAs are at $FFD0-$FFEF. $FFC0-$FFCF is the RAM under the ROM even
//  while the ROM is selected, as MAME's Apple /// driver has it.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Mmu::Read (Word address)
{
    int   page          = address >> s_kPageShift;
    bool  isRomSelected = (m_environment & kEnvRomSelect) != 0;
    bool  isRamUnderRom = address >= s_kFirstRamUnderRom && address <= s_kLastRamUnderRom;



    if (IsIoPage (page))
    {
        NoteDeviceAccess();

        return (m_io != nullptr) ? m_io->Read (address) : ReadFloatingBus();
    }

    if (page != s_kTopPage)
    {
        return m_readMap[(size_t) page][address & s_kOffsetMask];
    }

    if (IsViaAddress (address) && m_vias != nullptr)
    {
        NoteDeviceAccess();

        return m_vias->Read (address);
    }

    if (isRomSelected && !isRamUnderRom)
    {
        return m_rom[(size_t) (address - s_kRomBase)];
    }

    return *GetSystemBankCell (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  Every write at $C000 and above. During an extended access to one of these
//  pages the write goes to the extended page. Otherwise the I/O space and the
//  VIAs take theirs, and the rest go to RAM unless it is write-protected.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::Write (Word address, Byte value)
{
    int  page = address >> s_kPageShift;



    if (page == m_extendedPage)
    {
        m_extendedCells[address & s_kOffsetMask] = value;
        m_bus->MarkPointerWritten (&m_extendedCells[address & s_kOffsetMask]);
        return;
    }

    if (IsIoPage (page))
    {
        NoteDeviceAccess();

        if (m_io != nullptr)
        {
            m_io->Write (address, value);
        }

        return;
    }

    if (IsViaAddress (address) && m_vias != nullptr)
    {
        NoteDeviceAccess();

        m_vias->Write (address, value);
        return;
    }

    WriteRam (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteDeviceAccess
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::NoteDeviceAccess()
{
    if (m_accessListener != nullptr)
    {
        m_accessListener->OnDeviceAccess();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteRam
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::WriteRam (Word address, Byte value)
{
    Byte  * page = m_writeMap[(size_t) (address >> s_kPageShift)];



    if (page != nullptr)
    {
        page[address & s_kOffsetMask] = value;
        m_bus->MarkPointerWritten (&page[address & s_kOffsetMask]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
//  The RAM and ROM this device serves read without side effects; the I/O
//  space and the VIAs answer for themselves.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Mmu::TryPeekIo (Word address, Byte & value)
{
    int   page          = address >> s_kPageShift;
    bool  isRomSelected = (m_environment & kEnvRomSelect) != 0;
    bool  isRamUnderRom = address >= s_kFirstRamUnderRom && address <= s_kLastRamUnderRom;



    if (IsIoPage (page))
    {
        return (m_io != nullptr) ? m_io->TryPeekIo (address, value) : false;
    }

    if (IsViaAddress (address))
    {
        return (m_vias != nullptr) ? m_vias->TryPeekIo (address, value) : false;
    }

    if (page != s_kTopPage)
    {
        value = m_readMap[(size_t) page][address & s_kOffsetMask];
    }
    else if (isRomSelected && !isRamUnderRom)
    {
        value = m_rom[(size_t) (address - s_kRomBase)];
    }
    else
    {
        value = *GetSystemBankCell (address);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryBeginExtendedAccess
//
//  Enhanced indirect addressing. It is on only while the zero page register
//  is $18-$1F. The extension byte is in the system bank at the pointer's high
//  byte with the zero page XOR $0C as its page; with bit 7 set, its low bits
//  select the bank pair of the access. An access to $0000-$00FF goes to
//  the current zero page, as an ordinary one does. The page the access
//  touches is mapped from the extension byte's bank until the instruction is
//  done. resolved receives the address the access goes to, in its bank or
//  the system bank.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Mmu::TryBeginExtendedAccess (Byte pointerHigh, Word effectiveAddress, DebugAddress & resolved)
{
    Byte    extension = 0;
    int     page      = effectiveAddress >> s_kPageShift;



    if (!TryGetExtension (pointerHigh, effectiveAddress, extension))
    {
        return false;
    }

    m_extendedPage  = page;
    m_extension     = extension;
    m_extendedCells = GetExtendedPage (extension, effectiveAddress);
    resolved        = GetExtendedAddress (extension, effectiveAddress);

    m_bus->SetReadPage  (page, (m_extendedCells != nullptr) ? m_extendedCells : m_absentRead.data());
    m_bus->SetWritePage (page, (m_extendedCells != nullptr) ? m_extendedCells : m_absentWrite.data());

    m_extendedCells = (m_extendedCells != nullptr) ? m_extendedCells : m_absentWrite.data();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryResolveExtendedAccess
//
//  The address an extended access would go to, with no change to the map:
//  for the debugger, before the instruction runs.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Mmu::TryResolveExtendedAccess (Byte pointerHigh, Word effectiveAddress, DebugAddress & resolved) const
{
    Byte  extension = 0;



    if (!TryGetExtension (pointerHigh, effectiveAddress, extension))
    {
        return false;
    }

    resolved = GetExtendedAddress (extension, effectiveAddress);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetExtension
//
//  The extension byte for an indirect access through the pointer whose high
//  byte is at pointerHigh, when it extends the access.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Mmu::TryGetExtension (Byte pointerHigh, Word effectiveAddress, Byte & extension) const
{
    Word  extensionAddress = (Word) (((m_zeroPage ^ s_kExtensionPageXor) << s_kPageShift) | pointerHigh);



    if (m_zeroPage < s_kFirstExtendedZp || m_zeroPage > s_kLastExtendedZp)
    {
        return false;
    }

    extension = (Byte) (PeekSystem (extensionAddress) & s_kExtensionBits);

    return (extension & s_kExtensionEnable) != 0 && effectiveAddress >= s_kFirstExtendedAddress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndExtendedAccess
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::EndExtendedAccess()
{
    int  page = m_extendedPage;



    if (page >= 0)
    {
        m_extendedPage  = -1;
        m_extendedCells = nullptr;
        PublishPage (page);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  Fills the RAM with the DRAM power-on pattern from the shared Prng.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::PowerCycle (Prng & prng)
{
    DramPowerOnPattern::Fill (m_ram.data(), m_ram.size(), prng);
    m_ramPages.MarkAllWritten();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3Mmu::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte (m_environment);
    writer.WriteByte (m_zeroPage);
    writer.WriteByte (m_bank);
    writer.WriteBool (m_isLockedOut);

    m_ramPages.Save (writer, m_ram.data(), m_ram.size());

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3Mmu::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte  (m_environment);
    reader.ReadByte  (m_zeroPage);
    reader.ReadByte  (m_bank);
    reader.ReadBool  (m_isLockedOut);
    reader.ReadBytes (m_ram.data(), m_ram.size());

    m_ramPages.MarkAllWritten();
    m_extendedPage  = -1;
    m_extendedCells = nullptr;

    hr = reader.EndSection();
    CHR (hr);

    Remap();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Mmu::GetPageSource
//
//  The source of a page of the CPU's address space: the I/O space, the ROM,
//  the system bank, the selected bank, or nothing for an absent bank. Page 0
//  and the stack page are the pages the zero page register and the stack
//  selection move them to. A page under write protection has a suffix. In
//  Apple II emulation the source is an Apple II's.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3Mmu::GetPageSource (int page) const
{
    bool         isPrimaryStack = (m_environment & kEnvPrimaryStack) != 0;
    bool         isRomSelected  = (m_environment & kEnvRomSelect) != 0;
    bool         isProtected    = (m_environment & kEnvWriteProtect) != 0;
    int          systemPage     = page;
    std::string  source;



    if (m_isLockedOut)
    {
        return GetApple2PageSource (page);
    }

    if (page == 0)
    {
        systemPage = m_zeroPage;
    }
    else if (page == s_kStackPage)
    {
        systemPage = isPrimaryStack ? s_kStackPage : (m_zeroPage ^ s_kStackPageXor);
    }

    if (IsIoPage (page))
    {
        source = "I/O";
    }
    else if (page == s_kTopPage && !m_isLockedOut)
    {
        source = isRomSelected ? "ROM and VIAs" : "system and VIAs";
    }
    else if (isRomSelected && page >= s_kFirstRomPage)
    {
        source = "ROM";
    }
    else if (systemPage < s_kFirstBankPage || systemPage >= s_kFirstHighSystem)
    {
        source = "system";
    }
    else
    {
        source = IsBankPresent (m_bank) ? std::format ("bank {}", (int) m_bank) : "none";
    }

    if (isProtected && page >= s_kFirstIoPage)
    {
        source += " (write-protected)";
    }

    return source;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Mmu::GetPageMapping
//
//  What a page reads and writes, as the memory map bar draws it: the I/O
//  space, the ROM, the system bank, a numbered bank, or nothing for an absent
//  bank. A write to RAM at $C000 and above is ignored while write protection
//  is on. Page 0 and the stack page are the pages the zero page register and
//  the stack selection move them to. In Apple II emulation the mapping is an
//  Apple II's.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsMemoryMap::Page Apple3Mmu::GetPageMapping (int page) const
{
    bool                        isPrimaryStack = (m_environment & kEnvPrimaryStack) != 0;
    bool                        isRomSelected  = (m_environment & kEnvRomSelect) != 0;
    bool                        isProtected    = (m_environment & kEnvWriteProtect) != 0;
    int                         systemPage     = page;
    MemorySource                ram            = MemorySource::SystemBank;
    Byte                        ramBank        = 0;
    DiagnosticsMemoryMap::Page  mapping;



    if (m_isLockedOut)
    {
        return GetApple2PageMapping (page);
    }

    if (page == 0)
    {
        systemPage = m_zeroPage;
    }
    else if (page == s_kStackPage)
    {
        systemPage = isPrimaryStack ? s_kStackPage : (m_zeroPage ^ s_kStackPageXor);
    }

    if (systemPage >= s_kFirstBankPage && systemPage < s_kFirstHighSystem)
    {
        ram     = IsBankPresent (m_bank) ? MemorySource::Bank : MemorySource::None;
        ramBank = m_bank;
    }

    mapping.read      = ram;
    mapping.readBank  = ramBank;
    mapping.write     = ram;
    mapping.writeBank = ramBank;

    if (IsIoPage (page))
    {
        mapping.read  = MemorySource::Io;
        mapping.write = MemorySource::Io;
    }
    else if (page == s_kTopPage && !m_isLockedOut)
    {
        mapping.read = isRomSelected ? MemorySource::Rom : MemorySource::SystemBank;
    }
    else if (isRomSelected && page >= s_kFirstRomPage)
    {
        mapping.read = MemorySource::Rom;
    }

    if (isProtected && page >= s_kFirstIoPage && mapping.write != MemorySource::Io)
    {
        mapping.write = MemorySource::ProtectedRam;
    }

    return mapping;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Mmu::GetApple2PageMapping
//
//  A page as an Apple II has it: main RAM below $C000, the I/O page, the slot
//  ROMs, and the ROM at $D000. The Apple II Emulation disk loads that ROM into
//  the system bank and write protects it, so protected RAM there is ROM to
//  the program; while the disk loads it, it is RAM.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsMemoryMap::Page Apple3Mmu::GetApple2PageMapping (int page) const
{
    static constexpr int        kFirstRomPage = 0xD0;
    bool                        isRomSelected = (m_environment & kEnvRomSelect) != 0;
    bool                        isProtected   = (m_environment & kEnvWriteProtect) != 0;
    bool                        isIo          = IsIoPage (page);
    bool                        isAbsent      = page >= s_kFirstBankPage && page < s_kFirstHighSystem && !IsBankPresent (m_bank);
    bool                        isReadOnly    = isIo || isProtected || (isRomSelected && page >= s_kFirstRomPage);
    DiagnosticsMemoryMap::Page  mapping;



    mapping.read  = isAbsent ? MemorySource::None : MemorySource::Main;
    mapping.write = mapping.read;

    if (page == s_kFirstIoPage && isIo)
    {
        mapping.read  = MemorySource::Io;
        mapping.write = MemorySource::Io;
    }
    else if (page >= s_kFirstIoPage && isReadOnly)
    {
        mapping.read  = (page >= kFirstRomPage) ? MemorySource::Rom : MemorySource::SlotRom;
        mapping.write = MemorySource::None;
    }

    return mapping;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Mmu::GetApple2PageSource
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3Mmu::GetApple2PageSource (int page) const
{
    std::string  source = "none";



    switch (GetApple2PageMapping (page).read)
    {
    case MemorySource::Main:    source = "Main RAM"; break;
    case MemorySource::Io:      source = "I/O";      break;
    case MemorySource::SlotRom: source = "Slot ROM"; break;
    case MemorySource::Rom:     source = "ROM";      break;
    default:                                         break;
    }

    return source;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Mmu::GetDiagnostics
//
//  The environment, bank and zero page registers, the stack page they imply,
//  the lockout, and one row for each run of pages that read the same source.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Mmu::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    using P = IDiagnosticsProvider;

    static constexpr std::array<const char *, 8>  kEnvironmentBits = { "1 MHz", "I/O on", "Video on", "Reset key on", "Write protect", "Primary stack", "ROM select 2", "ROM select 1" };
    bool                                          isPrimaryStack    = (m_environment & kEnvPrimaryStack) != 0;
    Byte                                          stackPage         = isPrimaryStack ? s_kStackPage : (Byte) (m_zeroPage ^ s_kStackPageXor);
    DiagnosticsGroup                              registers         { "Registers", {} };
    DiagnosticsGroup                              mapping           { "Mapping", {} };
    DiagnosticsMemoryMap                          map;
    int                                           runStart          = 0;
    std::string                                   runSource         = GetPageSource (0);
    std::string                                   source;



    registers.rows.push_back (P::MakeByteRow ("Environment", m_environment, kEnvironmentBits));
    registers.rows.push_back (P::MakeHexRow  ("Bank",        m_bank,        P::kByteDigits));
    registers.rows.push_back (P::MakeHexRow  ("Zero page",   m_zeroPage,    P::kByteDigits));
    registers.rows.push_back (P::MakeHexRow  ("Stack page",  stackPage,     P::kByteDigits));
    registers.rows.push_back (P::MakeFlagRow ("Apple II emulation", m_isLockedOut));

    for (int page = 1; page <= kPageCount; page++)
    {
        source = (page < kPageCount) ? GetPageSource (page) : std::string();

        if (page < kPageCount && source == runSource)
        {
            continue;
        }

        mapping.rows.push_back (P::MakeTextRow (std::format ("${:02X}00-${:02X}FF", runStart, page - 1), runSource));

        runStart  = page;
        runSource = source;
    }

    snapshot.groups.push_back (std::move (registers));
    snapshot.groups.push_back (std::move (mapping));

    for (int page = 0; page < kPageCount; page++)
    {
        map.pages[(size_t) page] = GetPageMapping (page);
    }

    map.isBanked = !m_isLockedOut;
    snapshot.visual = std::move (map);
}
