#include "Pch.h"

#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Devices/Oki6242.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/Z80Card.h"





static constexpr int     s_kMemorySizes[]   = { 256, 512, 768, 960 };
static constexpr size_t  s_kUltra1SizeCount = 2;

static constexpr Word    s_kBankSelect      = 0xC073;
static constexpr int     s_kBankKB          = 64;

static constexpr Word    s_kClockFirst      = 0xC060;
static constexpr Word    s_kClockLast       = 0xC06F;
static constexpr Byte    s_kClockBits       = 0x0F;

//  The order that the Z-RAM II's banks are filled in, four at a time.
static constexpr Byte    s_kZRam2Banks[]    = { 3, 7, 11, 15, 1, 5, 9, 13, 2, 6, 10, 14, 4, 8, 12 };





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::ZRam
//
////////////////////////////////////////////////////////////////////////////////

ZRam::ZRam (Model model, int memoryKB, MemoryBus & bus, Apple2eMmu & mmu)
    : m_bus      (bus),
      m_mmu      (mmu),
      m_hostTime (&HostClock::GetLocalHostTime, HostTimeInput::kZRamClock)
{
    m_model    = model;
    m_memoryKB = GetNearestSizeKB (model, memoryKB);

    if (HasZ80 (model))
    {
        m_z80 = std::make_unique<Z80Card> (kControlSlot, bus, Z80Card::OddTState::kDropped);
        mmu.GetCxxxRouter()->SetWriteWatcher (m_z80.get());
    }

    if (HasClock (model))
    {
        m_clock = std::make_unique<Oki6242> ([this] { return ReadHostTime(); });
    }

    mmu.SetAuxBanks (GetBankNumbers (model, m_memoryKB));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::~ZRam
//
////////////////////////////////////////////////////////////////////////////////

ZRam::~ZRam() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::OnIoAccess
//
////////////////////////////////////////////////////////////////////////////////

bool ZRam::OnIoAccess (Word address, bool isWrite, Byte value, Byte & outValue)
{
    bool  isClock = m_clock != nullptr && address >= s_kClockFirst && address <= s_kClockLast;
    bool  isTaken = false;
    int   reg     = address - s_kClockFirst;



    m_timeRead.reset();

    if (isWrite && address == s_kBankSelect)
    {
        m_mmu.SelectAuxBank (value);
    }
    else if (isClock && isWrite)
    {
        m_clock->Write (reg, value);
    }
    else if (isClock)
    {
        outValue = (Byte) ((m_bus.ReadDevice (address) & ~s_kClockBits) | m_clock->Read (reg));
        isTaken  = true;
    }

    if (m_timeRead.has_value())
    {
        LogClockRead (address);
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::ReadHostTime
//
////////////////////////////////////////////////////////////////////////////////

HostTime ZRam::ReadHostTime()
{
    m_timeRead = m_hostTime.Read();

    return *m_timeRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::LogClockRead
//
////////////////////////////////////////////////////////////////////////////////

void ZRam::LogClockRead (Word address)
{
    std::string  text = HostClock::Format (*m_timeRead);
    IoEvent      event;



    if (m_commSink != nullptr)
    {
        event.kind    = IoEventKind::ClockRead;
        event.chip    = IoEventLog::kZRamClock;
        event.address = address;

        m_commSink->OnCommEvent (event, std::span<const Byte> (reinterpret_cast<const Byte *> (text.data()), text.size()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::PowerCycle
//
////////////////////////////////////////////////////////////////////////////////

void ZRam::PowerCycle()
{
    if (m_clock != nullptr)
    {
        m_clock->PowerCycle();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZRam::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);
    writer.WriteByte    ((Byte) m_model);
    writer.WriteUInt32  (static_cast<uint32_t> (m_memoryKB));

    m_mmu.SaveAuxBanks (writer);

    if (m_clock != nullptr)
    {
        hr = m_clock->SaveState (writer);
        CHR (hr);
    }

    if (m_z80 != nullptr)
    {
        hr = m_z80->SaveState (writer);
        CHR (hr);
    }

    hr = writer.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ZRam::LoadState (StateReader & reader)
{
    HRESULT   hr       = S_OK;
    uint16_t  version  = 0;
    Byte      model    = 0;
    uint32_t  memoryKB = 0;
    bool      isSame   = false;



    m_hostTime.ClearReplay();

    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte   (model);
    reader.ReadUInt32 (memoryKB);

    isSame = model == (Byte) m_model && memoryKB == static_cast<uint32_t> (m_memoryKB);
    CBREx (isSame, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = m_mmu.LoadAuxBanks (reader);
    CHR (hr);

    if (m_clock != nullptr)
    {
        hr = m_clock->LoadState (reader);
        CHR (hr);
    }

    if (m_z80 != nullptr)
    {
        hr = m_z80->LoadState (reader);
        CHR (hr);
    }

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::GetModelFromNumber
//
////////////////////////////////////////////////////////////////////////////////

ZRam::Model ZRam::GetModelFromNumber (int number)
{
    bool  isModel = number > (int) Model::kNone && number <= (int) Model::kZRam2;



    return isModel ? (Model) number : Model::kNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::GetMemorySizes
//
////////////////////////////////////////////////////////////////////////////////

std::span<const int> ZRam::GetMemorySizes (Model model)
{
    std::span<const int>  sizes (s_kMemorySizes);



    return model == Model::kUltra1 ? sizes.first (s_kUltra1SizeCount) : sizes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::GetNearestSizeKB
//
//  The largest size that isn't more than memoryKB, or the smallest size.
//
////////////////////////////////////////////////////////////////////////////////

int ZRam::GetNearestSizeKB (Model model, int memoryKB)
{
    int  nearest = s_kMemorySizes[0];



    for (int size : GetMemorySizes (model))
    {
        if (size <= memoryKB)
        {
            nearest = size;
        }
    }

    return nearest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::GetBankNumbers
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> ZRam::GetBankNumbers (Model model, int memoryKB)
{
    int                count = GetNearestSizeKB (model, memoryKB) / s_kBankKB;
    std::vector<Byte>  banks;



    for (int i = 0; i < count; i++)
    {
        banks.push_back (model == Model::kZRam2 ? s_kZRam2Banks[i] : (Byte) (i + 1));
    }

    return banks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::GetModelName
//
////////////////////////////////////////////////////////////////////////////////

const char * ZRam::GetModelName (Model model)
{
    switch (model)
    {
    case Model::kUltra1: return "Z-RAM Ultra 1";
    case Model::kUltra2: return "Z-RAM Ultra 2";
    case Model::kUltra3: return "Z-RAM Ultra 3";
    case Model::kZRam2:  return "Z-RAM II";
    default:             return "";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::GetDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void ZRam::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    Byte              bank   = m_mmu.GetAuxBank();
    const char      * memory = bank == 0 ? "the //c's" : m_mmu.HasAuxBank (bank) ? "the board's" : "none";
    DiagnosticsGroup  group  { "Memory", {} };



    group.rows.push_back (MakeTextRow ("Model",         GetModelName (m_model)));
    group.rows.push_back (MakeTextRow ("Memory",        std::format ("{} KB", m_memoryKB)));
    group.rows.push_back (MakeHexRow  ("Bank register", bank, kByteDigits));
    group.rows.push_back (MakeTextRow ("Bank's memory", memory));
    snapshot.groups.push_back (std::move (group));

    if (m_z80 != nullptr)
    {
        snapshot.groups.push_back (m_z80->MakeProcessorGroup());
    }

    if (m_clock != nullptr)
    {
        snapshot.groups.push_back (m_clock->MakeDiagnosticsGroup (m_hostTime.Peek()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::AddIoRegisters
//
////////////////////////////////////////////////////////////////////////////////

void ZRam::AddIoRegisters (std::vector<DiagnosticsIoRegister> & registers) const
{
    registers.push_back ({ s_kBankSelect, "Z-RAM: the auxiliary memory bank" });

    if (m_z80 != nullptr)
    {
        registers.push_back ({ m_z80->GetStart(), "Z-RAM: a write switches between the 6502 and the Z80" });
    }

    if (m_clock != nullptr)
    {
        for (int reg = 0; reg <= s_kClockLast - s_kClockFirst; reg++)
        {
            registers.push_back ({ (Word) (s_kClockFirst + reg), std::format ("Z-RAM clock: register {:X}, in the low four bits", reg) });
        }
    }
}
