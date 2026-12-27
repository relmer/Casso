#include "Pch.h"

#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Core/Prng.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Core/TextEncoding.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IDiagnosticsProvider.h"





static constexpr int       s_kBytesPerKB       = 1024;
static constexpr int       s_kLargest20BitKB   = 1024;
static constexpr uint32_t  s_k20BitMask        = 0x0FFFFF;
static constexpr Byte      s_kHighNibble       = 0xF0;
static constexpr Byte      s_kTopBit           = 0x80;
static constexpr Byte      s_kNoMemory         = 0xFF;

//  Smallest first. The built-in sizes are the slot card's first ones.
static constexpr int       s_kMemorySizes[]    = { 256, 512, 768, 1024, 4096, 8192 };
static constexpr size_t    s_kBuiltInSizeCount = 4;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionCard
//
////////////////////////////////////////////////////////////////////////////////

MemoryExpansionCard::MemoryExpansionCard (int slot, Form form, MemoryBus & bus)
    : m_slot     (slot),
      m_form     (form),
      m_bus      (bus),
      m_slotPage (slot, *this)
{
    m_ioStart   = static_cast<Word> (kSlotIoBase + slot * kSlotIoStride);
    m_ioEnd     = static_cast<Word> (m_ioStart + kSlotIoSize - 1);
    m_isEnabled = form == Form::BuiltIn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
//  ComponentRegistry factory for the slot card. MachineBuilder sets the
//  memory size.
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> MemoryExpansionCard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    constexpr int  kDefaultSlot = 7;
    int            slot         = config.hasSlot ? config.slot : kDefaultSlot;



    return make_unique<MemoryExpansionCard> (slot, Form::SlotCard, bus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMemorySizes
//
////////////////////////////////////////////////////////////////////////////////

std::span<const int> MemoryExpansionCard::GetMemorySizes (Form form)
{
    std::span<const int>  sizes (s_kMemorySizes);



    return form == Form::BuiltIn ? sizes.first (s_kBuiltInSizeCount) : sizes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNearestSizeKB
//
////////////////////////////////////////////////////////////////////////////////

int MemoryExpansionCard::GetNearestSizeKB (Form form, int memoryKB)
{
    int  nearest = kMinMemoryKB;



    for (int size : GetMemorySizes (form))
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
//  GetSizeText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryExpansionCard::GetSizeText (int memoryKB)
{
    constexpr int  kKBPerMB = 1024;



    return memoryKB < kKBPerMB ? std::format (L"{} KB", memoryKB) : std::format (L"{} MB", memoryKB / kKBPerMB);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMemory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryExpansionCard::SetMemory (int memoryKB, std::string & outErrors)
{
    HRESULT  hr     = S_OK;
    int      sizeKB = GetNearestSizeKB (m_form, memoryKB);



    outErrors.clear();

    m_ram.assign (static_cast<size_t> (sizeKB) * s_kBytesPerKB, 0);
    m_ramPages.Attach (&m_bus, m_ram.data(), m_ram.size(), kRamChunkPages);

    if (m_form == Form::SlotCard)
    {
        hr = m_firmware.Build (m_slot, sizeKB, outErrors);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryExpansionCard::Read (Word address)
{
    Word  offset = static_cast<Word> (address - m_ioStart);
    Byte  result = PeekRegister (offset);



    if (m_isEnabled && offset == kData)
    {
        SetAddressByte (kAddressLow, static_cast<Byte> (m_address[kAddressLow] + 1));
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
//  Read's byte, without the data register's increment.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryExpansionCard::TryPeekIo (Word address, Byte & value)
{
    value = PeekRegister (static_cast<Word> (address - m_ioStart));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekRegister
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryExpansionCard::PeekRegister (Word offset) const
{
    uint32_t  from   = 0;
    Byte      result = 0;



    if (!m_isEnabled || offset > kData)
    {
        return m_bus.GetFloatingBusValue();
    }

    if (offset == kData)
    {
        from   = GetAddress();
        result = from < m_ram.size() ? m_ram[from] : s_kNoMemory;
    }
    else
    {
        result = m_address[offset];

        if (offset == kAddressHigh && !HasHighNibble())
        {
            result = static_cast<Byte> (result | s_kHighNibble);
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
////////////////////////////////////////////////////////////////////////////////

void MemoryExpansionCard::Write (Word address, Byte value)
{
    Word      offset = static_cast<Word> (address - m_ioStart);
    uint32_t  to     = 0;



    if (!m_isEnabled || offset > kData)
    {
        return;
    }

    if (offset == kData)
    {
        to = GetAddress();

        if (to < m_ram.size())
        {
            m_ram[to] = value;
            m_ramPages.MarkWritten (to);
        }

        SetAddressByte (kAddressLow, static_cast<Byte> (m_address[kAddressLow] + 1));
    }
    else
    {
        SetAddressByte (offset, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
//  RESET turns off a slot card's registers. The memory and the address are
//  the same after it.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryExpansionCard::Reset()
{
    m_isEnabled           = m_form == Form::BuiltIn;
    m_isExpansionSelected = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
////////////////////////////////////////////////////////////////////////////////

void MemoryExpansionCard::SoftReset()
{
    Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  Dynamic memory has random contents when the power comes on.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryExpansionCard::PowerCycle (Prng & prng)
{
    Reset();

    m_address = {};
    prng.Fill (m_ram.data(), m_ram.size());
    m_ramPages.MarkAllWritten();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnSlotPageAccess
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryExpansionCard::OnSlotPageAccess (Word address, bool isWrite, Byte value)
{
    (void) isWrite;
    (void) value;

    if (m_firmware.IsBuilt())
    {
        m_isEnabled           = true;
        m_isExpansionSelected = true;
    }

    return PeekSlotPage (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekSlotPage
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryExpansionCard::PeekSlotPage (Word address) const
{
    return m_firmware.IsBuilt() ? m_firmware.GetSlotByte (address) : m_bus.GetFloatingBusValue();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
//  A sharing save, as each keyframe is, copies only the chunks of memory
//  written since the last one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryExpansionCard::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBool   (m_isEnabled);
    writer.WriteBool   (m_isExpansionSelected);
    writer.WriteBytes  (m_address.data(), m_address.size());
    writer.WriteUInt32 (static_cast<uint32_t> (m_ram.size()));

    m_ramPages.Save (writer, m_ram.data(), m_ram.size());

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  Fails with ERROR_INVALID_DATA for a card of another memory size, before
//  any field is set.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryExpansionCard::LoadState (StateReader & reader)
{
    HRESULT                          hr                    = S_OK;
    uint16_t                         version               = 0;
    uint32_t                         size                  = 0;
    bool                             isEnabled             = false;
    bool                             isExpansionSelected   = false;
    std::array<Byte, kAddressBytes>  address               = {};
    bool                             isSameSize            = false;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBool   (isEnabled);
    reader.ReadBool   (isExpansionSelected);
    reader.ReadBytes  (address.data(), address.size());
    reader.ReadUInt32 (size);

    hr = reader.GetResult();
    CHR (hr);

    isSameSize = size == m_ram.size();
    CBREx (isSameSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_isEnabled           = isEnabled;
    m_isExpansionSelected = isExpansionSelected;
    m_address             = address;

    reader.ReadBytes (m_ram.data(), m_ram.size());
    m_ramPages.MarkAllWritten();

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAddressByte
//
////////////////////////////////////////////////////////////////////////////////

void MemoryExpansionCard::SetAddressByte (size_t index, Byte value)
{
    bool  isRollover = (m_address[index] & s_kTopBit) != 0 && (value & s_kTopBit) == 0;



    m_address[index] = value;

    if (isRollover && index + 1 < kAddressBytes)
    {
        SetAddressByte (index + 1, static_cast<Byte> (m_address[index + 1] + 1));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAddress
//
////////////////////////////////////////////////////////////////////////////////

uint32_t MemoryExpansionCard::GetAddress() const
{
    uint32_t  address = m_address[kAddressLow]
                      | (m_address[kAddressMiddle] << 8)
                      | (m_address[kAddressHigh]   << 16);



    return HasHighNibble() ? address : address & s_k20BitMask;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasHighNibble
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryExpansionCard::HasHighNibble() const
{
    return GetMemoryKB() > s_kLargest20BitKB;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionCard::AddDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void MemoryExpansionCard::AddDiagnostics (DiagnosticsGroup & group) const
{
    static constexpr int  kAddressDigits = 6;
    using                 Row            = IDiagnosticsProvider;
    uint32_t              address        = GetAddress();



    group.rows.push_back (Row::MakeTextRow ("Memory",          TextEncoding::WideToNarrow (GetSizeText (GetMemoryKB()))));
    group.rows.push_back (Row::MakeHexRow  ("Address",         address, kAddressDigits));
    group.rows.push_back (Row::MakeHexRow  ("Byte at address", address < m_ram.size() ? m_ram[address] : s_kNoMemory, IDiagnosticsProvider::kByteDigits));
    group.rows.push_back (Row::MakeFlagRow ("Registers",       m_isEnabled));

    if (m_form == Form::SlotCard)
    {
        group.rows.push_back (Row::MakeFlagRow ("Expansion ROM", m_isExpansionSelected));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionCard::AddRegisterDescriptions
//
////////////////////////////////////////////////////////////////////////////////

void MemoryExpansionCard::AddRegisterDescriptions (std::vector<DiagnosticsIoRegister> & registers, const std::string & owner) const
{
    registers.push_back ({ static_cast<Word> (m_ioStart + kAddressLow),    owner + ": address, low byte" });
    registers.push_back ({ static_cast<Word> (m_ioStart + kAddressMiddle), owner + ": address, middle byte" });
    registers.push_back ({ static_cast<Word> (m_ioStart + kAddressHigh),   owner + ": address, high byte" });
    registers.push_back ({ static_cast<Word> (m_ioStart + kData),          owner + ": the byte at the address; an access adds 1 to the address" });
}
