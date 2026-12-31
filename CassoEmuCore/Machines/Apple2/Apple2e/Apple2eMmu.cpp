#include "Pch.h"

#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Core/DramPowerOnPattern.h"
#include "Core/MemoryBus.h"
#include "Core/Prng.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/MemoryMap.h"
#include "Debugger/Reply.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/ExpansionRomBus.h"
#include "Machines/Apple2/Common/NoSlotClock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Memory map constants
//
////////////////////////////////////////////////////////////////////////////////

static constexpr int  kAuxRamSize         = 0x10000;
static constexpr int  kPageSize           = 0x100;

//  What an auxiliary bank with no memory reads as.
static constexpr Byte s_kNoRamByte        = 0xFF;

static constexpr int  kZeroPageFirst      = 0x00;
static constexpr int  kZeroPageLast       = 0x01;

static constexpr int  kText04_07First     = 0x04;
static constexpr int  kText04_07Last      = 0x07;

static constexpr int  kHires20_3FFirst    = 0x20;
static constexpr int  kHires20_3FLast     = 0x3F;

static constexpr int  kMain02_BFFirst     = 0x02;
static constexpr int  kMain02_BFLast      = 0xBF;

//  Where the language card's auxiliary RAM is in the buffer when a card's
//  processor uses it, and the page bit that the card can invert.
static constexpr int  kProcessorLcOffset  = 0xC000;
static constexpr int  kInvertedPageBit    = 0x80;
static constexpr int  kUnderTextSize      = 0x400;





////////////////////////////////////////////////////////////////////////////////
//
//  IsTextPage
//
////////////////////////////////////////////////////////////////////////////////

static bool IsTextPage (int page)
{
    return page >= kText04_07First && page <= kText04_07Last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu
//
////////////////////////////////////////////////////////////////////////////////

Apple2eMmu::Apple2eMmu()
    : m_auxRam     (kAuxRamSize, 0),
      m_cxxxRouter (*this)
{
    m_auxRead  = m_auxRam.data();
    m_auxWrite = m_auxRam.data();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~Apple2eMmu
//
////////////////////////////////////////////////////////////////////////////////

Apple2eMmu::~Apple2eMmu() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  Initialize
//
//  Wires the MMU to the bus and to the main RAM buffer. Aux RAM is owned
//  internally (m_auxRam). Caches the bus pointer for later RebindPageTable
//  calls. The auxRam / internalRom / lc / ssBank parameters are accepted
//  for contract symmetry; current Phase 2 routing only needs the main RAM
//  page-table pointers.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2eMmu::Initialize (
    MemoryBus            *   bus,
    RamDevice            *   mainRam,
    RamDevice            *   auxRam,
    RomDevice            *   internalRom,
    LanguageCard         *   lc,
    AppleSoftSwitchBank  *   ssBank)
{
    HRESULT  hr = S_OK;



    UNREFERENCED_PARAMETER (auxRam);
    UNREFERENCED_PARAMETER (internalRom);
    UNREFERENCED_PARAMETER (lc);

    CBR (bus     != nullptr);
    CBR (mainRam != nullptr);

    m_bus        = bus;
    m_mainRamPtr = mainRam->GetData();
    m_ssBank     = ssBank;

    m_auxPages.Attach (m_bus, m_auxRam.data(), m_auxRam.size());
    if (!m_bankRam.empty())
    {
        m_bankPages.Attach (m_bus, m_bankRam.data(), m_bankRam.size(), kBankChunkPages);
    }

    m_bus->AddDevice (&m_cxxxRouter);

    RebindPageTable();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachInternalCxxxRom / AttachSlotRom
//
//  Caller (EmulatorShell or test fixture) hands ROM bytes to the MMU's
//  router. Slot N occupies $CN00-$CNFF; internal ROM covers $C100-$CFFF
//  (3840 bytes). The router decides per-byte which source wins based on
//  INTCXROM / SLOTC3ROM / INTC8ROM.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::AttachInternalCxxxRom (vector<Byte> data)
{
    m_cxxxRouter.SetInternalRom (move (data));

    // SetInternalRom move-reassigns the router's buffer (e.g. a //c $C028 bank
    // flip), so re-point the page table at the new bytes.
    RebindCxxxInternalRom();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachSlotRom
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::AttachSlotRom (int slot, vector<Byte> data)
{
    m_cxxxRouter.SetSlotRom (slot, move (data));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRamRd / SetRamWrt / SetAltZp / Set80Store / SetIntCxRom / SetSlotC3Rom
//
//  Each setter mutates the flag and remaps the affected page-table region.
//  No-op if state is unchanged.
//
//  RAMRD remaps only the reads and RAMWRT only the writes, since software
//  switches them often. With 80STORE on they re-resolve the hires page as
//  well as the main region, because ResolveMain02_BF skips $2000-$3FFF then.
//  PAGE2 selects that page's bank only while HIRES is also on. In 80-column
//  text mode (80STORE on, HIRES off) RAMRD and RAMWRT select it, and without
//  the remap, aux writes would go to main.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SetRamRd (bool v)
{
    if (m_ramRd == v)
    {
        return;
    }

    m_ramRd = v;
    ResolveMain02_BF (SelectMainRead(), nullptr);

    if (m_store80)
    {
        ResolveHires20_3F();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRamWrt
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SetRamWrt (bool v)
{
    if (m_ramWrt == v)
    {
        return;
    }

    m_ramWrt = v;
    ResolveMain02_BF (nullptr, SelectMainWrite());

    if (m_store80)
    {
        ResolveHires20_3F();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAltZp
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SetAltZp (bool v)
{
    if (m_altZp == v)
    {
        return;
    }

    m_altZp = v;
    ResolveZeroPage();

    // ALTZP also swaps the language card's $D000-$FFFF RAM between the main and
    // aux banks, so re-point its read-page window to the new side.
    if (m_lc != nullptr)
    {
        m_lc->RebindWindow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Set80Store
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::Set80Store (bool v)
{
    if (m_store80 == v)
    {
        return;
    }

    m_store80 = v;

    ResolveText04_07  ();
    ResolveHires20_3F();
    ResolveMain02_BF  (SelectMainRead(), SelectMainWrite());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetIntCxRom
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SetIntCxRom (bool v)
{
    m_intCxRom = v;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSlotC3Rom
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SetSlotC3Rom (bool v)
{
    m_slotC3Rom = v;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetIntC8Rom
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::ResetIntC8Rom()
{
    m_intC8Rom = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSoftSwitchChanged
//
//  Invoked by the soft-switch bank when display flags (PAGE2, HIRES, TEXT,
//  MIXED) change. The 80STORE-routed regions ($0400-$07FF text page and
//  $2000-$3FFF hires page) re-resolve here so per-access banking stays a
//  page-table lookup with zero branching.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::OnSoftSwitchChanged()
{
    ResolveText04_07   ();
    ResolveHires20_3F  ();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSoftReset
//
//  Per audit §10 / Sather UTAIIe: soft reset on //e clears the MMU paging
//  flags but preserves RAM contents.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::OnSoftReset()
{
    m_ramRd     = false;
    m_ramWrt    = false;
    m_altZp     = false;
    m_store80   = false;
    m_intCxRom  = false;
    m_slotC3Rom = false;
    m_intC8Rom  = false;

    RebindPageTable();

    if (m_clock != nullptr)
    {
        m_clock->Reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPowerCycle
//
//  Power-on defaults match soft reset for the flags, then aux RAM gets the
//  same DRAM power-on pattern as the rest of the //e's memory. The board's
//  other banks are filled from a copy of the Prng, so the parts after this one
//  start the same with and without the board.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::OnPowerCycle (Prng & prng)
{
    Prng  bankPrng (0);



    OnSoftReset();

    DramPowerOnPattern::Fill (m_auxRam.data(), m_auxRam.size(), prng);

    m_auxPages.MarkAllWritten();

    if (!m_bankRam.empty())
    {
        bankPrng = prng;

        DramPowerOnPattern::Fill (m_bankRam.data(), m_bankRam.size(), bankPrng);

        m_bankPages.MarkAllWritten();

        SelectAuxBank (0);
    }

    if (m_clock != nullptr)
    {
        m_clock->PowerCycle();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RebindPageTable
//
//  Re-resolves every region that the MMU controls. Called on Initialize, on
//  full resets, on a load, and once the CPU's default mapping is in place.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::RebindPageTable()
{
    ResolveZeroPage   ();
    ResolveMain02_BF  (SelectMainRead(), SelectMainWrite());
    ResolveText04_07  ();
    ResolveHires20_3F();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RebindCxxxInternalRom
//
//  Point the read-page table at the router's internal $C100-$CFFF ROM for the
//  pages it serves as static internal ROM (the //c). Passive pages become
//  inline reads; reactive/arbitrated pages (and every page on the //e) resolve
//  to null and stay on the router's Read handler. Called after any internal-ROM
//  attach, including a //c bank flip.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::RebindCxxxInternalRom()
{
    if (m_bus == nullptr)
    {
        return;
    }

    for (int page = 0xC1; page <= 0xCF; page++)
    {
        m_bus->SetReadPage (page, m_cxxxRouter.GetFastMapReadPtr (page));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnableNoSlotClock
//
//  Puts a no-slot clock, reading the host's local time, under the internal ROM
//  at $C3xx and $C8xx, and re-points the read pages that the clock now serves.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::EnableNoSlotClock()
{
    m_clock = std::make_unique<NoSlotClock> (&HostClock::GetLocalHostTime);

    m_cxxxRouter.SetClockHandler (m_clock.get());

    RebindCxxxInternalRom();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveZeroPage
//
//  $0000-$01FF (zero page + stack). ALTZP routes the entire region to
//  aux RAM for both reads and writes.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::ResolveZeroPage()
{
    if (m_bus == nullptr || m_mainRamPtr == nullptr)
    {
        return;
    }

    MapPages (kZeroPageFirst,
              kZeroPageLast,
              m_altZp ? m_auxRead  : m_mainRamPtr,
              m_altZp ? m_auxWrite : m_mainRamPtr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MapPages
//
//  Maps a run of pages to the same pages of a 64 KB bank, one bank for reads
//  and one for writes. A null bank skips that side.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::MapPages (
    int     firstPage,
    int     lastPage,
    Byte  * readBank,
    Byte  * writeBank)
{
    int  count  = lastPage - firstPage + 1;
    int  offset = firstPage * kPageSize;



    if (m_underText != nullptr)
    {
        MapProcessorPages (firstPage, lastPage, readBank, writeBank);
        return;
    }

    if (readBank != nullptr)
    {
        m_bus->SetReadPages (firstPage, count, readBank + offset);
    }

    if (writeBank != nullptr)
    {
        m_bus->SetWritePages (firstPage, count, writeBank + offset);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MapProcessorPages
//
//  MapPages with a card in the auxiliary slot whose processor uses the
//  auxiliary memory. Its pages at consecutive addresses aren't consecutive in
//  the buffer while address bit 15 is inverted, so each is mapped by itself.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::MapProcessorPages (
    int     firstPage,
    int     lastPage,
    Byte  * readBank,
    Byte  * writeBank)
{
    for (int page = firstPage; page <= lastPage; page++)
    {
        if (readBank != nullptr)
        {
            m_bus->SetReadPage (page, readBank == m_auxRead ? GetProcessorReadPage (page) : readBank + (page * kPageSize));
        }

        if (writeBank != nullptr)
        {
            m_bus->SetWritePage (page, writeBank == m_auxWrite ? GetProcessorWritePage (page) : writeBank + (page * kPageSize));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveMain02_BF
//
//  $0200-$BFFF main routing under RAMRD/RAMWRT. The text and hires
//  carve-outs are re-applied by their own resolvers afterwards (when
//  80STORE is on). Pages $02-$03 / $08-$1F / $40-$BF are always pure
//  RAMRD/RAMWRT regions; pages $04-$07 and $20-$3F we touch only when
//  80STORE is OFF (otherwise the carve-out resolvers own them). Any change
//  to RAMRD or RAMWRT must therefore also run ResolveHires20_3F while
//  80STORE is on, since it routes $20-$3F by them while HIRES is off. A null
//  bank skips the reads or the writes.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::ResolveMain02_BF (Byte * readBank, Byte * writeBank)
{
    if (m_bus == nullptr || m_mainRamPtr == nullptr)
    {
        return;
    }

    if (!m_store80)
    {
        MapPages (kMain02_BFFirst, kMain02_BFLast, readBank, writeBank);
        return;
    }

    MapPages (kMain02_BFFirst,     kText04_07First  - 1, readBank, writeBank);
    MapPages (kText04_07Last  + 1, kHires20_3FFirst - 1, readBank, writeBank);
    MapPages (kHires20_3FLast + 1, kMain02_BFLast,       readBank, writeBank);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectMainRead / SelectMainWrite
//
//  The main or aux bank, by RAMRD / RAMWRT.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::SelectMainRead()
{
    return m_ramRd ? m_auxRead : m_mainRamPtr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::SelectMainWrite
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::SelectMainWrite()
{
    return m_ramWrt ? m_auxWrite : m_mainRamPtr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetProcessorReadPage
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::GetProcessorReadPage (int page)
{
    return m_isProcessorRunning && !IsTextPage (page) ? m_processorValue.data() : GetProcessorPage (page);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetProcessorWritePage
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::GetProcessorWritePage (int page)
{
    return m_isProcessorRunning && !IsTextPage (page) ? m_droppedRam.data() : GetProcessorPage (page);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetProcessorPage
//
//  The page of the auxiliary slot's card at a 6502 address. The text page is
//  the display's whether or not the address is inverted.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::GetProcessorPage (int page)
{
    int     inverted = m_isAuxInverted && !IsTextPage (page) ? page ^ kInvertedPageBit : page;
    Byte  * memory   = m_auxRam.data() + (inverted * kPageSize);



    if (inverted != page && IsTextPage (inverted))
    {
        memory = m_underText + ((inverted - kText04_07First) * kPageSize);
    }

    return memory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::ConnectAuxProcessor
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::ConnectAuxProcessor (Byte * underText)
{
    m_underText          = underText;
    m_isAuxInverted      = false;
    m_isProcessorRunning = false;

    m_processorValue.assign (LanguageCard::kAuxRamSize, 0);
    m_droppedRam.assign     (kPageSize, 0);

    if (m_lc != nullptr)
    {
        m_lc->SetAuxHome (m_auxRam.data() + kProcessorLcOffset);
    }

    BindProcessorMemory();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::SetAuxProcessorState
//
//  The value changes twice for each character that a CP/M program displays, and
//  it is stored in place, so the pages are pointed again only for the others.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SetAuxProcessorState (bool isInverted, bool isRunning, Byte value)
{
    if (m_processorValue[0] != value)
    {
        std::fill (m_processorValue.begin(), m_processorValue.end(), value);
    }

    if (m_isAuxInverted != isInverted || m_isProcessorRunning != isRunning)
    {
        m_isAuxInverted      = isInverted;
        m_isProcessorRunning = isRunning;

        BindProcessorMemory();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::BindProcessorMemory
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::BindProcessorMemory()
{
    int     lcOffset = m_isAuxInverted ? kProcessorLcOffset ^ (kInvertedPageBit * kPageSize) : kProcessorLcOffset;
    Byte  * lcWindow = m_isProcessorRunning ? m_processorValue.data() : m_auxRam.data() + lcOffset;



    RebindPageTable();

    if (m_lc != nullptr)
    {
        m_lc->SelectAuxRam (lcWindow, !m_isProcessorRunning);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::SetAuxBanks
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SetAuxBanks (std::span<const Byte> banks)
{
    m_bankNumbers.assign (banks.begin(), banks.end());
    m_bankRam.assign     (banks.size() * kAuxRamSize, 0);
    m_noRam.assign       (kAuxRamSize, s_kNoRamByte);
    m_droppedRam.assign  (kAuxRamSize, 0);

    if (m_bus != nullptr)
    {
        m_bankPages.Attach (m_bus, m_bankRam.data(), m_bankRam.size(), kBankChunkPages);
    }

    SelectAuxBank (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::FindAuxBank
//
//  The 64 KB of a bank; null for a bank that the board doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::FindAuxBank (Byte bank)
{
    auto    found = std::ranges::find (m_bankNumbers, bank);
    Byte  * ram   = nullptr;



    if (bank == 0)
    {
        ram = m_auxRam.data();
    }
    else if (found != m_bankNumbers.end())
    {
        ram = m_bankRam.data() + (found - m_bankNumbers.begin()) * kAuxRamSize;
    }

    return ram;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::SelectAuxBank
//
//  The language card's window of a bank is the bank's last 16 KB. Bank 0's is
//  in the card. A null page in the bus's table would send the access to the
//  device list, where main RAM is, so a bank that isn't there has pages too.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SelectAuxBank (Byte bank)
{
    Byte  * ram      = FindAuxBank (bank);
    Byte  * lcWindow = nullptr;



    if (ram == nullptr && m_noRam.empty())
    {
        return;
    }

    m_auxBank  = bank;
    m_auxRead  = (ram != nullptr) ? ram : m_noRam.data();
    m_auxWrite = (ram != nullptr) ? ram : m_droppedRam.data();

    if (bank != 0)
    {
        lcWindow = m_auxRead + (kAuxRamSize - LanguageCard::kAuxRamSize);
    }

    RebindPageTable();

    if (m_lc != nullptr)
    {
        m_lc->SelectAuxRam (lcWindow, ram != nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveText04_07
//
//  $0400-$07FF text page 1. With 80STORE on, PAGE2 chooses aux/main for
//  both reads and writes (independent of RAMRD/RAMWRT). With 80STORE off,
//  routing reverts to RAMRD/RAMWRT. PAGE2 / HIRES are read from the
//  soft-switch bank pointer captured at Initialize.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::ResolveText04_07()
{
    bool     page2 = false;
    Byte *   read  = nullptr;
    Byte *   write = nullptr;



    // Nothing wired yet (pre-Initialize): the page table is not ours to touch.
    if (m_bus != nullptr && m_mainRamPtr != nullptr)
    {
        if (!m_store80)
        {
            // 80STORE off: routing follows RAMRD / RAMWRT, which can differ
            // between read and write -- hence two banks.
            MapPages (kText04_07First, kText04_07Last, SelectMainRead(), SelectMainWrite());
        }
        else
        {
            // 80STORE on: PAGE2 alone picks the bank, for reads AND writes,
            // so one bank serves both.
            page2 = (m_ssBank != nullptr) && m_ssBank->IsPage2();
            read  = page2 ? m_auxRead  : m_mainRamPtr;
            write = page2 ? m_auxWrite : m_mainRamPtr;

            MapPages (kText04_07First, kText04_07Last, read, write);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveHires20_3F
//
//  $2000-$3FFF hires page 1. Banked only when 80STORE AND HIRES are both
//  on; PAGE2 then chooses aux/main. Otherwise routing follows
//  RAMRD/RAMWRT (or main if both clear).
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::ResolveHires20_3F()
{
    bool     page2  = false;
    bool     hires  = false;
    bool     banked = false;
    Byte *   read   = nullptr;
    Byte *   write  = nullptr;



    // Same shape as ResolveText04_07, but hires needs BOTH 80STORE and HIRES
    // before PAGE2 gets to choose the bank.
    if (m_bus != nullptr && m_mainRamPtr != nullptr)
    {
        if (m_ssBank != nullptr)
        {
            page2 = m_ssBank->IsPage2();
            hires = m_ssBank->IsHiresMode();
        }

        banked = m_store80 && hires;

        if (!banked)
        {
            MapPages (kHires20_3FFirst, kHires20_3FLast, SelectMainRead(), SelectMainWrite());
        }
        else
        {
            read  = page2 ? m_auxRead  : m_mainRamPtr;
            write = page2 ? m_auxWrite : m_mainRamPtr;

            MapPages (kHires20_3FFirst, kHires20_3FLast, read, write);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetDiagnostics
//
//  Each MMU switch as a row of its own, with a tip on what it does and the
//  addresses that set and clear it, the language card's state where there is
//  one, and the page map. The switches are not one register, so they are not
//  packed into a byte.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    DiagnosticsGroup     switches { "Switches", {} };
    DiagnosticsGroup     lc       { "Language card", {} };



    switches.rows.push_back (MakeFlagRow ("RAMRD",     m_ramRd,     "On, reads of $0200-$BFFF come from aux RAM; off, from main RAM. $C003 sets it, $C002 clears it."));
    switches.rows.push_back (MakeFlagRow ("RAMWRT",    m_ramWrt,    "On, writes to $0200-$BFFF go to aux RAM; off, to main RAM. $C005 sets it, $C004 clears it."));
    switches.rows.push_back (MakeFlagRow ("ALTZP",     m_altZp,     "On, the zero page, the stack and $D000-$FFFF are aux memory; off, main. $C009 sets it, $C008 clears it."));
    switches.rows.push_back (MakeFlagRow ("80STORE",   m_store80,   "On, PAGE2 chooses main or aux for the text page, and with HIRES for hi-res page 1, in place of RAMRD and RAMWRT. $C001 sets it, $C000 clears it."));
    switches.rows.push_back (MakeFlagRow ("INTCXROM",  m_intCxRom,  "On, the internal ROM is at $C100-$CFFF in place of the slots' ROMs. $C007 sets it, $C006 clears it."));
    switches.rows.push_back (MakeFlagRow ("SLOTC3ROM", m_slotC3Rom, "On, slot 3's ROM is at $C300-$C3FF; off, the internal 80-column firmware. $C00B sets it, $C00A clears it."));
    switches.rows.push_back (MakeFlagRow ("INTC8ROM",  m_intC8Rom,  "On, the internal ROM is at $C800-$CFFF. An access to $C3xx with SLOTC3ROM off sets it, and an access to $CFFF clears it."));

    if (m_ssBank != nullptr)
    {
        switches.rows.push_back (MakeFlagRow ("PAGE2", m_ssBank->IsPage2(),     "With 80STORE on, aux memory for the text page, and with HIRES for hi-res page 1; otherwise, display page 2. $C055 sets it, $C054 clears it."));
        switches.rows.push_back (MakeFlagRow ("HIRES", m_ssBank->IsHiresMode(), "Hi-res graphics, and with 80STORE and PAGE2 on, hi-res page 1 in aux memory. $C057 sets it, $C056 clears it."));
    }

    if (m_hasBankRegister)
    {
        switches.rows.push_back (MakeTextRow ("Aux bank (RamWorks)", std::format ("${:02X}{}", m_auxBank, IsAuxBankInstalled() ? "" : " (not installed)")));
        switches.rows.back().tip = "The RamWorks has many 64K banks, and one at a time is used as auxiliary memory. This is the bank in use now. A program picks it by writing the bank number to $C073. 80-column text and double hi-res graphics always come from bank $00.";
    }

    snapshot.groups.push_back (std::move (switches));

    if (m_lc != nullptr)
    {
        lc.rows.push_back (MakeFlagRow ("Read RAM",  m_lc->IsReadRam()));
        lc.rows.push_back (MakeFlagRow ("Write RAM", m_lc->IsWriteRam()));
        lc.rows.push_back (MakeTextRow ("Bank",      m_lc->IsBank2() ? "2" : "1"));
        lc.rows.push_back (MakeTextRow ("Side",      m_altZp ? "aux" : "main"));
        snapshot.groups.push_back (std::move (lc));
    }

    AddMapDiagnostics (snapshot);
    snapshot.visual = GetMemoryMap();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::AddMapDiagnostics
//
//  What each range of addresses reads from and writes to now, as MAP lists it.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::AddMapDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    std::vector<SoftSwitch>  switches =
    {
        { "RAMRD",     m_ramRd     },
        { "RAMWRT",    m_ramWrt    },
        { "ALTZP",     m_altZp     },
        { "80STORE",   m_store80   },
        { "INTCXROM",  m_intCxRom  },
        { "SLOTC3ROM", m_slotC3Rom },
        { "INTC8ROM",  m_intC8Rom  },
    };
    DiagnosticsGroup  map { "Memory map", {} };



    if (m_ssBank != nullptr)
    {
        switches.push_back ({ "PAGE2", m_ssBank->IsPage2() });
        switches.push_back ({ "HIRES", m_ssBank->IsHiresMode() });
    }

    if (m_lc != nullptr)
    {
        switches.push_back ({ "LCREAD",  m_lc->IsReadRam() });
        switches.push_back ({ "LCWRITE", m_lc->IsWriteRam() });
        switches.push_back ({ "LCBANK2", m_lc->IsBank2() });
    }

    for (const MemoryMapRange & range : MemoryMap::Build (switches, GetExpansionSlot()))
    {
        map.rows.push_back (MakeTextRow (std::format ("${:04X}-${:04X}", range.first, range.last),
                                         (range.read == range.write) ? range.read : std::format ("read {}, write {}", range.read, range.write)));
    }

    snapshot.groups.push_back (std::move (map));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetMemoryMap
//
//  RAM pages by where the bus's page table points them, which is what the CPU
//  reads and writes; the I/O page, the $C100-$CFFF ROM by the Cxxx switches,
//  and the language-card area by its read and write enables.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsMemoryMap Apple2eMmu::GetMemoryMap() const
{
    constexpr int         kIoPage   = 0xC0;
    constexpr int         kLcFirst  = 0xD0;
    constexpr int         kBankLast = 0xDF;
    DiagnosticsMemoryMap  map;
    MemorySource          lcBank    = (m_lc != nullptr && m_lc->IsBank2()) ? MemorySource::LcBank2 : MemorySource::LcBank1;



    for (int page = 0; page < (int) DiagnosticsMemoryMap::kPageCount; page++)
    {
        DiagnosticsMemoryMap::Page  & entry = map.pages[(size_t) page];
        MemorySource                  ram   = MemorySource::None;

        if (page < kIoPage)
        {
            entry.read  = (m_bus != nullptr) ? GetRamSource (m_bus->GetShadowReadPage  ((Word) (page * kPageSize))) : MemorySource::None;
            entry.write = (m_bus != nullptr) ? GetRamSource (m_bus->GetShadowWritePage ((Word) (page * kPageSize))) : MemorySource::None;
        }
        else if (page == kIoPage)
        {
            entry.read  = MemorySource::Io;
            entry.write = MemorySource::Io;
        }
        else if (page < kLcFirst)
        {
            entry.read  = GetCxxxSource (page);
            entry.write = MemorySource::None;
        }
        else
        {
            ram         = (page <= kBankLast) ? lcBank : MemorySource::LcBank2;
            entry.read  = (m_lc != nullptr && m_lc->IsReadRam())  ? ram : MemorySource::Rom;
            entry.write = (m_lc != nullptr && m_lc->IsWriteRam()) ? ram : MemorySource::None;
        }
    }

    map.expansionSlot = (m_intCxRom || m_intC8Rom) ? 0 : GetExpansionSlot();
    return map;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetRamSource
//
////////////////////////////////////////////////////////////////////////////////

MemorySource Apple2eMmu::GetRamSource (const Byte * page) const
{
    if (page == nullptr || IsNoCell (page))
    {
        return MemorySource::None;
    }

    return IsAuxCell (page) ? MemorySource::Aux : MemorySource::Main;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::IsUnderText
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2eMmu::IsUnderText (const Byte * cell) const
{
    return m_underText != nullptr && cell >= m_underText && cell < m_underText + kUnderTextSize;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::IsInside
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2eMmu::IsInside (const vector<Byte> & ram, const Byte * cell)
{
    uintptr_t  first = (uintptr_t) ram.data();
    uintptr_t  where = (uintptr_t) cell;



    return where >= first && where - first < ram.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetCxxxSource
//
//  INTCXROM, or a machine with no slots, puts the internal ROM over every
//  slot; with INTCXROM off, $C300 reads internal ROM unless SLOTC3ROM is on,
//  and $C800-$CFFF is internal while INTC8ROM is on. Otherwise $C800-$CEFF
//  is the selected card's ROM, and $CF00-$CFFF, which deselects every card,
//  reads the floating bus.
//
////////////////////////////////////////////////////////////////////////////////

MemorySource Apple2eMmu::GetCxxxSource (int page) const
{
    constexpr int  kSlot3Page    = 0xC3;
    constexpr int  kExpansionRom = 0xC8;
    constexpr int  kDeselectPage = 0xCF;



    if (m_intCxRom || !m_cxxxRouter.HasExternalSlots())
    {
        return MemorySource::Rom;
    }

    if (page == kSlot3Page)
    {
        return m_slotC3Rom ? MemorySource::SlotRom : MemorySource::Rom;
    }

    if (page >= kExpansionRom && m_intC8Rom)
    {
        return MemorySource::Rom;
    }

    if (page >= kExpansionRom)
    {
        return (page < kDeselectPage && GetExpansionSlot() != 0) ? MemorySource::SlotRom : MemorySource::None;
    }

    return MemorySource::SlotRom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetExpansionSlot
//
//  The slot of the card whose expansion ROM is selected; 0 for none, and on
//  a machine with no card that has one.
//
////////////////////////////////////////////////////////////////////////////////

int Apple2eMmu::GetExpansionSlot() const
{
    const ExpansionRomBus  * bus = m_cxxxRouter.GetExpansionRomBus();



    return (bus != nullptr) ? bus->GetSelectedSlot() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2eMmu::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBool  (m_ramRd);
    writer.WriteBool  (m_ramWrt);
    writer.WriteBool  (m_altZp);
    writer.WriteBool  (m_store80);
    writer.WriteBool  (m_intCxRom);
    writer.WriteBool  (m_slotC3Rom);
    writer.WriteBool  (m_intC8Rom);

    m_auxPages.Save (writer, m_auxRam.data(), m_auxRam.size());

    writer.WriteBool (m_clock != nullptr);

    if (m_clock != nullptr)
    {
        hr = m_clock->SaveState (writer);
        CHR (hr);
    }

    hr = writer.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  The setters are bypassed: each re-resolves only what its own switch moves
//  and skips an unchanged value, so the whole table is rebuilt once instead.
//  Loading a section from before the clock was saved doesn't change the
//  clock's registers. Every load clears the times journaled for a replay.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2eMmu::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBool  (m_ramRd);
    reader.ReadBool  (m_ramWrt);
    reader.ReadBool  (m_altZp);
    reader.ReadBool  (m_store80);
    reader.ReadBool  (m_intCxRom);
    reader.ReadBool  (m_slotC3Rom);
    reader.ReadBool  (m_intC8Rom);
    reader.ReadBytes (m_auxRam.data(), m_auxRam.size());

    m_auxPages.MarkAllWritten();

    if (m_clock != nullptr)
    {
        m_clock->ClearReplay();
    }

    if (version >= kClockStateVersion)
    {
        hr = LoadClockState (reader);
        CHR (hr);
    }

    hr = reader.EndSection();
    CHR (hr);

    RebindPageTable();

    if (m_lc != nullptr)
    {
        m_lc->RebindWindow();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveAuxBanks
//
//  The banks are in the order of m_bankNumbers.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SaveAuxBanks (StateWriter & writer) const
{
    writer.WriteByte (m_auxBank);

    m_bankPages.Save (writer, m_bankRam.data(), m_bankRam.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadAuxBanks
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2eMmu::LoadAuxBanks (StateReader & reader)
{
    HRESULT  hr       = S_OK;
    Byte     selected = 0;



    reader.ReadByte  (selected);
    reader.ReadBytes (m_bankRam.data(), m_bankRam.size());

    m_bankPages.MarkAllWritten();

    hr = reader.GetResult();
    CHR (hr);

    SelectAuxBank (selected);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadClockState
//
//  The no-slot clock's section, when the saved machine had one. A machine
//  without the clock skips it, and a saved machine without one leaves this
//  machine's clock as it is.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2eMmu::LoadClockState (StateReader & reader)
{
    HRESULT  hr       = S_OK;
    bool     hasClock = false;



    reader.ReadBool (hasClock);

    hr = reader.GetResult();
    CHR (hr);

    BAIL_OUT_IF (!hasClock, S_OK);

    if (m_clock != nullptr)
    {
        hr = m_clock->LoadState (reader);
        CHR (hr);
    }
    else
    {
        hr = reader.SkipSection();
        CHR (hr);
    }

Error:
    return hr;
}




