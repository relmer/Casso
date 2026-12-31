#include "Pch.h"

#include "Apple3System.h"
#include "Apple2EmulationImage.h"
#include "Apple3ProFileCard.h"
#include "Core/InterruptController.h"
#include "Core/MemoryBus.h"
#include "Core/Prng.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"





static constexpr Word  s_kFirstIo = 0xC000;
static constexpr Word  s_kLastIo  = 0xCFFF;
static constexpr Word  s_kGraphicsBase = 0x2000;

//  The first state version with the count of blanking pulses.
static constexpr uint16_t  s_kFirstWithBlankingEnds = 2;

//  The Apple II monitor's reset entry, the address its reset jumps through,
//  and that address's check byte. The check byte the Apple II Emulation disk
//  writes does not match, so the monitor's reset starts the language cold.
static constexpr Word  s_kApple2ResetVector  = 0xFFFC;
static constexpr Word  s_kApple2SoftEntry    = 0x03F2;
static constexpr Word  s_kApple2PowerUpByte  = 0x03F4;
static constexpr Word  s_kApple2LanguageCold = 0xE000;
static constexpr Byte  s_kApple2StalePowerUp = 0x46;

//  The switch that selects the built-in drive, which the Apple ///'s ROM
//  turns on before it boots.
static constexpr Word  s_kInternalDriveOn    = 0xC0D4;

//  The VIA registers as the Apple ///'s ROM and then the Apple II Emulation
//  disk's loader set them, in the order written. The E VIA's port A, with
//  bit 6 an output driven low, is the lockout.
struct Apple3EmulationViaWrite
{
    Word  address;
    Byte  value;
};

static constexpr Apple3EmulationViaWrite  s_kEmulationViaWrites[] =
{
    { 0xFFD3, 0xFF },    // D data direction A
    { 0xFFD2, 0xFF },    // D data direction B
    { 0xFFD0, 0x00 },    // D port B: the zero page register
    { 0xFFDF, 0xFC },    // D port A: the environment register
    { 0xFFDC, 0xC0 },    // D peripheral control
    { 0xFFE2, 0x3F },    // E data direction B
    { 0xFFE0, 0x00 },    // E port B
    { 0xFFEC, 0x30 },    // E peripheral control
    { 0xFFE3, 0x4F },    // E data direction A
    { 0xFFEF, 0xB0 },    // E port A
};





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3System
//
////////////////////////////////////////////////////////////////////////////////

Apple3System::Apple3System (MemoryBus & bus)
    : m_bus       (bus),
      m_vias      (m_mmu),
      m_slots     (bus, m_vias),
      m_pseudoDma (bus, m_mmu, m_slots),
      m_video     (m_characterSet),
      m_analog    (m_timeBase),
      m_acia      (kAciaAddress),
      m_io        (bus, m_mmu, m_keyboard, m_video, m_slots, m_disk, m_analog, m_acia, m_clock, m_sound)
{
    m_acia.SetDiagnosticsName ("apple3.serial", "Serial port");
    m_clock.SetMachineTime ([this] () { return m_timeBase.GetMilliseconds(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~Apple3System
//
////////////////////////////////////////////////////////////////////////////////

Apple3System::~Apple3System() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  AttachProFileCard
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3System::AttachProFileCard (int slot, std::unique_ptr<ProFileDrive> drive)
{
    HRESULT  hr       = S_OK;
    bool     inRange  = slot >= 1 && slot <= Apple3Slots::kSlotCount;
    bool     hasDrive = drive != nullptr;
    size_t   index    = 0;



    CBRAEx (inRange,  E_INVALIDARG);
    CBRAEx (hasDrive, E_INVALIDARG);

    index = (size_t) (slot - 1);

    m_proFileCards[index] = std::make_unique<Apple3ProFileCard> (slot, m_bus);
    m_proFileCards[index]->SetDrive (std::move (drive));
    m_slots.SetCard (slot, m_proFileCards[index].get());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetProFileCard
//
//  The card in `slot`, or null for a slot without one.
//
////////////////////////////////////////////////////////////////////////////////

Apple3ProFileCard * Apple3System::GetProFileCard (int slot)
{
    bool  inRange = slot >= 1 && slot <= Apple3Slots::kSlotCount;



    return inRange ? m_proFileCards[(size_t) (slot - 1)].get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Initialize
//
//  Builds the memory map over the bus, puts the I/O space and the VIAs
//  behind it, and wires the interrupt sources.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3System::Initialize (InterruptController & interrupts, size_t ramBytes, const std::vector<Byte> & rom)
{
    HRESULT  hr = S_OK;



    m_interrupts = &interrupts;

    hr = m_mmu.Initialize (&m_bus, ramBytes, rom);
    CHR (hr);

    m_mmu.AttachIo   (&m_io);
    m_mmu.AttachVias (&m_vias);
    m_mmu.SetAccessListener (this);
    m_bus.AddDevice  (&m_mmu);

    hr = m_vias.AttachInterruptController (&interrupts);
    CHR (hr);

    hr = m_acia.AttachInterruptController (&interrupts);
    CHR (hr);

    m_acia.SetCpuClockHz (kViaClockHz);

    m_keyboard.AttachVias (&m_vias);
    m_video.AttachVias    (&m_vias);
    m_video.SetSystemReader   ([this] (Word address) { return m_mmu.PeekSystem (address); });
    m_video.SetGraphicsReader ([this] (Word address) { return m_mmu.PeekPhysical (0, (Word) (address - s_kGraphicsBase)); });
    m_video.SetBeamSource     ([this] () { return m_timeBase.GetFirstUndrawnLine(); });
    m_video.SetScrollSource   ([this] () { return (int) m_disk.GetDiskII().GetLines().GetPhases(); });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFetchAccess
//
//  What most of an instruction's cycles access: its code and, usually, its
//  data. The ROM when it runs from the selected ROM, the I/O space when it
//  runs there, and RAM otherwise.
//
////////////////////////////////////////////////////////////////////////////////

Apple3Access Apple3System::GetFetchAccess (Word pc) const
{
    Byte          environment = m_mmu.GetEnvironment();
    bool          isRom       = (environment & Apple3Mmu::kEnvRomSelect) != 0 && pc >= kRomStart;
    bool          isIo        = (environment & Apple3Mmu::kEnvIoEnable) != 0 && pc >= s_kFirstIo && pc <= s_kLastIo;
    Apple3Access  access      = Apple3Access::Ram;



    if (isRom)
    {
        access = Apple3Access::Rom;
    }
    else if (isIo)
    {
        access = Apple3Access::Io;
    }

    return access;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnInstruction
//
//  The cycles that accessed the VIAs, the 6551 or the clock chip run at
//  1 MHz; the rest are charged as the instruction's fetch region. An
//  instruction in the ROM's page $F8 also moves its bytes of a block transfer.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Apple3System::OnInstruction (uint32_t cycles, Word pc)
{
    uint32_t  slow         = std::min (cycles, m_vias.TakeAccessCount() + m_io.TakeSlowAccessCount());
    bool      isAciaActive = m_acia.IsActive();
    uint32_t  ticks        = 0;



    if (Apple3PseudoDma::IsTransferPage (pc))
    {
        OnDeviceAccess();
        m_pseudoDma.OnInstruction (pc, cycles);
    }

    if (isAciaActive)
    {
        CatchUp();
    }

    if (m_isAccessed || m_dueTicks == 0)
    {
        ApplyClocks();
    }

    ticks = m_timeBase.ChargeCycles (cycles - slow, GetFetchAccess (pc));

    if (slow > 0)
    {
        ticks += m_timeBase.ChargeCycles (slow, Apple3Access::Fspace);
    }

    if (m_isAccessed || isAciaActive || m_timeBase.GetTicks() >= m_dueTicks || m_keyboard.HasNewLatch())
    {
        SyncDevices (isAciaActive);
    }
    else
    {
        m_isSyncPending = true;
    }

    return ticks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyClocks
//
//  The CPU speed and the screen switch, which only a write to the D VIA or the
//  debugger changes.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::ApplyClocks()
{
    Byte  environment = m_mmu.GetEnvironment();



    m_timeBase.SetOneMhz   ((environment & Apple3Mmu::kEnvSlowClock) != 0);
    m_disk.SetOneMhz       ((environment & Apple3Mmu::kEnvSlowClock) != 0);
    m_timeBase.SetScreenOn ((environment & Apple3Mmu::kEnvScreen) != 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSyncDeferred
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::SetSyncDeferred (bool isDeferred)
{
    CatchUp();

    m_isSyncDeferred = isDeferred;
    m_dueTicks       = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDeviceAccess
//
//  During an instruction, before each of its accesses to a device: the devices
//  are brought to the instruction's start, and synced again after it.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::OnDeviceAccess()
{
    m_isAccessed = true;
    CatchUp();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CatchUp
//
//  Runs the devices over the instructions since the last sync. Nothing was due
//  in them, and the 6551 was idle. A new key is not taken here: its journal
//  entry is at the end of an instruction.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::CatchUp()
{
    if (m_isSyncPending)
    {
        m_isSyncPending = false;
        SyncTime (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncDevices
//
//  Brings the devices to the current time after an instruction, then the lines
//  between them. An idle 6551 only counts the time.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::SyncDevices (bool isAciaActive)
{
    m_video.SetScreenOn ((m_mmu.GetEnvironment() & Apple3Mmu::kEnvScreen) != 0);
    m_disk.SetApple2Mode (m_mmu.IsLockedOut());

    SyncTime (isAciaActive);

    m_keyboard.UpdateInterruptLine();

    m_clock.Sync();

    // The clock chip's interrupt is E VIA CA1, active on a falling edge.
    m_vias.GetE().SetCa1 (!m_clock.IsInterruptAsserted());

    m_sound.SetDacPort (m_vias.GetE().GetPortB());

    if (m_interrupts != nullptr)
    {
        m_vias.SetInterruptLine (m_interrupts->IsAnyAsserted());
    }

    m_isAccessed    = false;
    m_isSyncPending = false;
    m_dueTicks      = m_isSyncDeferred ? GetNextDueTicks() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncTime
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::SyncTime (bool isAciaActive)
{
    uint64_t  master    = m_timeBase.GetMasterClocks();
    uint32_t  viaCycles = (uint32_t) ((master - m_viaMasterClocks) / kMasterPerViaCycle);
    uint64_t  blankings = m_timeBase.GetBlankingEnds();



    m_viaMasterClocks += (uint64_t) viaCycles * kMasterPerViaCycle;

    if (viaCycles > 0)
    {
        m_vias.Tick (viaCycles);

        if (isAciaActive)
        {
            m_acia.Tick (viaCycles);
        }
        else
        {
            m_acia.SkipIdle (viaCycles);
        }
    }

    m_vias.GetE().CountPulses ((uint32_t) (blankings - m_blankingEnds));
    m_blankingEnds = blankings;

    m_vias.SetBlanking (m_timeBase.IsBlanked());
    m_disk.SyncToTicks (m_timeBase.GetTicks());
    m_video.OnBeamLine (m_timeBase.GetLine());
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNextDueTicks
//
//  The tick count of the first event that is not an access: vertical blank, the
//  floppy controller's timers, a VIA timer's interrupt, or the clock chip's
//  next millisecond while one of its interrupts is enabled.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple3System::GetNextDueTicks() const
{
    uint32_t  viaCycles = m_vias.GetCyclesToInterrupt();
    uint32_t  pulses    = m_vias.GetE().GetPulsesToInterrupt();
    uint64_t  due       = std::min (m_timeBase.GetTicksAtBlankChange(), m_disk.GetNextEventTicks());



    if (viaCycles != Via6522::kNoInterrupt)
    {
        due = std::min (due, m_timeBase.GetTicksAtMaster (m_viaMasterClocks + (uint64_t) viaCycles * kMasterPerViaCycle));
    }

    if (pulses != Via6522::kNoInterrupt)
    {
        due = std::min (due, m_timeBase.GetTicksAtBlankingEnd (pulses));
    }

    if (m_clock.IsInterruptEnabled())
    {
        due = std::min (due, m_timeBase.GetTicksAtNextMillisecond());
    }

    return std::max<uint64_t> (due, 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerOn
//
//  RAM and the character set come up with random contents, and the reset
//  line resets the VIAs, which selects the ROM.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::PowerOn (Prng & prng)
{
    m_mmu.PowerCycle (prng);
    m_characterSet.PowerOn (prng);
    m_disk.PowerOn (prng);
    m_clock.PowerOn();

    Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnterApple2Emulation
//
////////////////////////////////////////////////////////////////////////////////

Word Apple3System::EnterApple2Emulation (const Apple2EmulationImage & image)
{
    std::span<const Byte>  firmware = image.GetFirmware();
    std::span<const Byte>  rom      = image.GetRom();
    Word                   entry    = 0;



    for (size_t i = 0; i < firmware.size(); i++)
    {
        m_mmu.PokeSystem ((Word) (Apple2EmulationImage::kFirmwareBase + i), firmware[i]);
    }

    for (size_t i = 0; i < rom.size(); i++)
    {
        m_mmu.PokeSystem ((Word) (Apple2EmulationImage::kRomBase + i), rom[i]);
    }

    m_mmu.PokeSystem (s_kApple2SoftEntry,     (Byte) (s_kApple2LanguageCold & 0xFF));
    m_mmu.PokeSystem (s_kApple2SoftEntry + 1, (Byte) (s_kApple2LanguageCold >> 8));
    m_mmu.PokeSystem (s_kApple2PowerUpByte,   s_kApple2StalePowerUp);

    m_characterSet.SetGlyphs (image.GetGlyphs().first<Apple3CharacterSet::kSize>());

    m_disk.Write (s_kInternalDriveOn, 0);

    for (const Apple3EmulationViaWrite & write : s_kEmulationViaWrites)
    {
        m_vias.Write (write.address, write.value);
    }

    entry = (Word) (m_mmu.PeekSystem (s_kApple2ResetVector) | (m_mmu.PeekSystem (s_kApple2ResetVector + 1) << 8));

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::Reset()
{
    m_vias.Reset();
    m_acia.Reset();
    m_disk.Reset();
    m_keyboard.Reset();

    for (std::unique_ptr<Apple3ProFileCard> & card : m_proFileCards)
    {
        if (card != nullptr)
        {
            card->Reset();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PressResetKey
//
//  Reset without Control is an NMI, and environment bit 4 gates it as it
//  gates Control-Reset. Under the Apple II lockout the keyboard logic also
//  pulls the slots' reset line, as an Apple II's reset does (SVC sheet 9).
//  The VIAs aren't reset, so the lockout stays on.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3System::PressResetKey()
{
    bool  isEnabled = IsResetKeyEnabled();



    if (isEnabled && m_vias.IsLockedOut())
    {
        m_slots.ResetCards();
    }

    return isEnabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStateParts
//
//  A save or a load of the parts starts here, so they are brought to the
//  current time first.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::GetStateParts (std::vector<IMachineState *> & outParts)
{
    CatchUp();

    outParts.push_back (this);
    outParts.push_back (&m_mmu);
    outParts.push_back (&m_vias);
    outParts.push_back (&m_slots);
    outParts.push_back (&m_timeBase);
    outParts.push_back (&m_characterSet);
    outParts.push_back (&m_video);
    outParts.push_back (&m_keyboard);
    outParts.push_back (&m_disk);
    outParts.push_back (&m_analog);
    outParts.push_back (&m_acia);
    outParts.push_back (&m_clock);
    outParts.push_back (&m_sound);

    for (std::unique_ptr<Apple3ProFileCard> & card : m_proFileCards)
    {
        if (card != nullptr)
        {
            outParts.push_back (card.get());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3System::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);
    writer.WriteUInt64  (m_viaMasterClocks);
    writer.WriteUInt64  (m_blankingEnds);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3System::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadUInt64 (m_viaMasterClocks);

    if (version >= s_kFirstWithBlankingEnds)
    {
        reader.ReadUInt64 (m_blankingEnds);
    }

    m_isSyncPending = false;
    m_isAccessed    = false;
    m_dueTicks      = 0;

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3System::GetDiagnosticsProviders
//
////////////////////////////////////////////////////////////////////////////////

void Apple3System::GetDiagnosticsProviders (std::vector<const IDiagnosticsProvider *> & outProviders) const
{
    outProviders.push_back (&m_mmu);
    outProviders.push_back (&m_vias.GetPanelD());
    outProviders.push_back (&m_vias.GetPanelE());
    outProviders.push_back (&m_video);
    outProviders.push_back (&m_characterSet);
    outProviders.push_back (&m_keyboard);
    outProviders.push_back (&m_disk);
    outProviders.push_back (&m_sound);
    outProviders.push_back (&m_clock);
    outProviders.push_back (&m_acia);
    outProviders.push_back (&m_analog);
    outProviders.push_back (&m_slots);
}
