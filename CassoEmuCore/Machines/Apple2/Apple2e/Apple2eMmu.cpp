#include "Pch.h"

#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Core/DramPowerOnPattern.h"
#include "Core/MemoryBus.h"
#include "Core/Prng.h"
#include "Devices/RamDevice.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/NoSlotClock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Memory map constants
//
////////////////////////////////////////////////////////////////////////////////

static constexpr int  kAuxRamSize         = 0x10000;
static constexpr int  kPageSize           = 0x100;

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
    : m_auxRam      (kAuxRamSize, 0),
      m_noRam       (LanguageCard::kAuxRamSize, 0xFF),
      m_droppedPage (kPageSize, 0),
      m_cxxxRouter  (*this)
{
    m_auxBase = m_auxRam.data();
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
//  RAMRD and RAMWRT re-resolve the hires page as well as the main region.
//  With 80STORE on, ResolveMain02_BF leaves $2000-$3FFF to ResolveHires20_3F,
//  but PAGE2 only takes that page over while HIRES is also on. In 80-column
//  text mode -- 80STORE on, HIRES off -- the page still follows RAMRD and
//  RAMWRT, and a remap that skipped it would leave aux writes landing in main.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SetRamRd (bool v)
{
    if (m_ramRd == v)
    {
        return;
    }

    m_ramRd = v;
    ResolveMain02_BF();
    ResolveHires20_3F();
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
    ResolveMain02_BF();
    ResolveHires20_3F();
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
    ResolveMain02_BF  ();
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
//  same DRAM power-on pattern as the rest of the //e's memory.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::OnPowerCycle (Prng & prng)
{
    OnSoftReset();

    DramPowerOnPattern::Fill (m_auxRam.data(), m_auxRam.size(), prng);

    for (auto & [number, bank] : m_auxBanks)
    {
        DramPowerOnPattern::Fill (bank.data(), bank.size(), prng);
    }

    if (!m_auxBanks.empty())
    {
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
//  Re-resolves every region that the MMU controls. Called once on
//  Initialize and on full resets.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::RebindPageTable()
{
    ResolveZeroPage   ();
    ResolveMain02_BF  ();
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

    for (int page = kZeroPageFirst; page <= kZeroPageLast; page++)
    {
        Byte *  main = m_mainRamPtr + (page * kPageSize);

        m_bus->SetReadPage  (page, m_altZp ? GetAuxReadPage  (page) : main);
        m_bus->SetWritePage (page, m_altZp ? GetAuxWritePage (page) : main);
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
//  to RAMRD or RAMWRT must therefore also run ResolveHires20_3F, which
//  still routes $20-$3F by them while HIRES is off.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::ResolveMain02_BF()
{
    if (m_bus == nullptr || m_mainRamPtr == nullptr)
    {
        return;
    }

    for (int page = kMain02_BFFirst; page <= kMain02_BFLast; page++)
    {
        bool    inText   = (page >= kText04_07First  && page <= kText04_07Last);
        bool    inHires  = (page >= kHires20_3FFirst && page <= kHires20_3FLast);
        Byte  * readPtr  = nullptr;
        Byte  * writePtr = nullptr;

        if (m_store80 && (inText || inHires))
        {
            continue;
        }

        readPtr = SelectMainRead  (page);
        writePtr = SelectMainWrite (page);

        m_bus->SetReadPage  (page, readPtr);
        m_bus->SetWritePage (page, writePtr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectMainRead / SelectMainWrite
//
//  Helpers returning the per-page main vs. aux pointer based on
//  RAMRD / RAMWRT.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::SelectMainRead (int page)
{
    return m_ramRd ? GetAuxReadPage (page) : m_mainRamPtr + (page * kPageSize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::SelectMainWrite
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::SelectMainWrite (int page)
{
    return m_ramWrt ? GetAuxWritePage (page) : m_mainRamPtr + (page * kPageSize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetAuxReadPage
//
//  A page of the selected auxiliary bank. A null page in the bus's table would
//  send the access to the device list, where main RAM is, so a bank that isn't
//  there has pages too.
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::GetAuxReadPage (int page)
{
    if (m_underText != nullptr)
    {
        return m_isProcessorRunning && !IsTextPage (page) ? m_processorValue.data() : GetProcessorPage (page);
    }

    return m_auxBase != nullptr ? m_auxBase + (page * kPageSize) : m_noRam.data();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::GetAuxWritePage
//
////////////////////////////////////////////////////////////////////////////////

Byte * Apple2eMmu::GetAuxWritePage (int page)
{
    if (m_underText != nullptr)
    {
        return m_isProcessorRunning && !IsTextPage (page) ? m_droppedPage.data() : GetProcessorPage (page);
    }

    return m_auxBase != nullptr ? m_auxBase + (page * kPageSize) : m_droppedPage.data();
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
    m_auxBanks.clear();

    for (Byte number : banks)
    {
        m_auxBanks[number].assign (kAuxRamSize, 0);
    }

    SelectAuxBank (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eMmu::SelectAuxBank
//
//  The language card's window of a bank is the bank's last 16 KB. Bank 0's is
//  in the card.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eMmu::SelectAuxBank (Byte bank)
{
    auto    found    = m_auxBanks.find (bank);
    Byte  * lcWindow = nullptr;



    if (bank == 0)
    {
        m_auxBase = m_auxRam.data();
    }
    else if (found != m_auxBanks.end())
    {
        m_auxBase = found->second.data();
        lcWindow  = m_auxBase + (kAuxRamSize - LanguageCard::kAuxRamSize);
    }
    else
    {
        m_auxBase = nullptr;
        lcWindow  = m_noRam.data();
    }

    RebindPageTable();

    if (m_lc != nullptr)
    {
        m_lc->SelectAuxRam (lcWindow, m_auxBase != nullptr);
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
    Byte *   main  = nullptr;
    int      page  = 0;



    // Nothing wired yet (pre-Initialize): the page table is not ours to touch.
    if (m_bus != nullptr && m_mainRamPtr != nullptr)
    {
        if (!m_store80)
        {
            // 80STORE off: routing follows RAMRD / RAMWRT, which can differ
            // between read and write -- hence two pointers per page.
            for (page = kText04_07First; page <= kText04_07Last; page++)
            {
                m_bus->SetReadPage  (page, SelectMainRead  (page));
                m_bus->SetWritePage (page, SelectMainWrite (page));
            }
        }
        else
        {
            // 80STORE on: PAGE2 alone picks the bank, for reads AND writes,
            // so one pointer serves both.
            page2 = (m_ssBank != nullptr) && m_ssBank->IsPage2();

            for (page = kText04_07First; page <= kText04_07Last; page++)
            {
                main = m_mainRamPtr + (page * kPageSize);

                m_bus->SetReadPage  (page, page2 ? GetAuxReadPage  (page) : main);
                m_bus->SetWritePage (page, page2 ? GetAuxWritePage (page) : main);
            }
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
    Byte *   main   = nullptr;
    int      page   = 0;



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
            for (page = kHires20_3FFirst; page <= kHires20_3FLast; page++)
            {
                m_bus->SetReadPage  (page, SelectMainRead  (page));
                m_bus->SetWritePage (page, SelectMainWrite (page));
            }
        }
        else
        {
            for (page = kHires20_3FFirst; page <= kHires20_3FLast; page++)
            {
                main = m_mainRamPtr + (page * kPageSize);

                m_bus->SetReadPage  (page, page2 ? GetAuxReadPage  (page) : main);
                m_bus->SetWritePage (page, page2 ? GetAuxWritePage (page) : main);
            }
        }
    }
}
