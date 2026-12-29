#include "Pch.h"

#include "Machines/Apple2/Apple2c/ZRam.h"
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
    : m_bus (bus),
      m_mmu (mmu)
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
        m_clock = std::make_unique<Oki6242> (&HostClock::GetLocalHostTime);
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

    return isTaken;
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
