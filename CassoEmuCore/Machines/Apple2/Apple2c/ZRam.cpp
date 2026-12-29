#include "Pch.h"

#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Core/MemoryBus.h"
#include "Machines/Apple2/Common/CxxxRomRouter.h"
#include "Machines/Apple2/Common/Z80Card.h"





static constexpr int     s_kMemorySizes[]   = { 256, 512, 768, 960 };
static constexpr size_t  s_kUltra1SizeCount = 2;





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::ZRam
//
////////////////////////////////////////////////////////////////////////////////

ZRam::ZRam (Model model, int memoryKB, MemoryBus & bus, CxxxRomRouter & router)
{
    m_model    = model;
    m_memoryKB = GetNearestSizeKB (model, memoryKB);

    if (HasZ80 (model))
    {
        m_z80 = std::make_unique<Z80Card> (kControlSlot, bus, kTStatesPerCycle);
        router.SetWriteWatcher (m_z80.get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZRam::~ZRam
//
////////////////////////////////////////////////////////////////////////////////

ZRam::~ZRam() = default;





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
