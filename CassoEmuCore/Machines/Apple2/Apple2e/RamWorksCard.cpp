#include "Pch.h"

#include "Machines/Apple2/Apple2e/RamWorksCard.h"
#include "Core/MachineConfig.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"





//  Smallest first. The main board has up to 1 MB. The expanders add 512 KB or
//  2 MB to a full one.
static constexpr int   s_kMemorySizes[]   = { 256, 512, 1024, 1536, 3072 };

//  The first bank of each block of eight, in the order the sizes add them. The
//  2 MB expander's banks aren't consecutive.
static constexpr Byte  s_kBlockBanks[]    = { 0x00, 0x08, 0x10, 0x30, 0x50, 0x70 };
static constexpr int   s_kBanksPerBlock   = 8;





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
//  ComponentRegistry factory. MachineBuilder calls Connect.
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> RamWorksCard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    (void) config;
    (void) bus;

    return make_unique<RamWorksCard>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMemorySizes
//
////////////////////////////////////////////////////////////////////////////////

std::span<const int> RamWorksCard::GetMemorySizes()
{
    return s_kMemorySizes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNearestSizeKB
//
////////////////////////////////////////////////////////////////////////////////

int RamWorksCard::GetNearestSizeKB (int memoryKB)
{
    int  limit   = memoryKB > 0 ? memoryKB : kDefaultMemoryKB;
    int  nearest = kMinMemoryKB;



    for (int size : s_kMemorySizes)
    {
        if (size <= limit)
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

std::wstring RamWorksCard::GetSizeText (int memoryKB)
{
    constexpr int  kKBPerMB = 1024;



    if (memoryKB < kKBPerMB)
    {
        return std::format (L"{} KB", memoryKB);
    }

    return (memoryKB % kKBPerMB == 0) ? std::format (L"{} MB",    memoryKB / kKBPerMB)
                                      : std::format (L"{:.1f} MB", static_cast<double> (memoryKB) / kKBPerMB);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBankNumbers
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> RamWorksCard::GetBankNumbers (int memoryKB)
{
    size_t             count = static_cast<size_t> (GetNearestSizeKB (memoryKB) / kBankKB);
    std::vector<Byte>  banks;



    for (Byte first : s_kBlockBanks)
    {
        for (int i = 0; i < s_kBanksPerBlock && banks.size() < count; i++)
        {
            banks.push_back (static_cast<Byte> (first + i));
        }
    }

    return banks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Connect
//
//  Bank 0 is the MMU's 64 KB, so it isn't one of the banks the MMU adds.
//
////////////////////////////////////////////////////////////////////////////////

void RamWorksCard::Connect (Apple2eMmu & mmu, int memoryKB)
{
    std::vector<Byte>  banks = GetBankNumbers (memoryKB);



    m_mmu      = &mmu;
    m_memoryKB = GetNearestSizeKB (memoryKB);

    mmu.SetAuxBanks           (std::span<const Byte> (banks).subspan (1));
    mmu.EnableAuxBankRegister();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RamWorksCard::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    CBR (m_mmu != nullptr);

    writer.BeginSection (kStateTag, kStateVersion);
    writer.WriteUInt32  (static_cast<uint32_t> (m_memoryKB));

    m_mmu->SaveAuxBanks (writer);

    hr = writer.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  Fails with ERROR_INVALID_DATA for a board of another size, before any field
//  is set.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT RamWorksCard::LoadState (StateReader & reader)
{
    HRESULT   hr         = S_OK;
    uint16_t  version    = 0;
    uint32_t  memoryKB   = 0;
    bool      isSameSize = false;



    CBR (m_mmu != nullptr);

    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadUInt32 (memoryKB);

    hr = reader.GetResult();
    CHR (hr);

    isSameSize = memoryKB == static_cast<uint32_t> (m_memoryKB);
    CBREx (isSameSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = m_mmu->LoadAuxBanks (reader);
    CHR (hr);

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}
