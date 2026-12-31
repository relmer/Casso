#include "Pch.h"

#include "Machines/Apple2/Apple2eGs/GsIoPage.h"
#include "Machines/Apple2/Apple2gs/FpiClock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GsIoPage::FindDevice
//
////////////////////////////////////////////////////////////////////////////////

MemoryDevice * GsIoPage::FindDevice (Word address) const
{
    constexpr Word  kFirstGsRegister = 0xC031;
    constexpr Word  kLastGsRegister  = 0xC03F;
    MemoryDevice  * device           = &m_keyboard;



    if (address >= m_scc.GetStart() && address <= m_scc.GetEnd())
    {
        device = &m_scc;
    }
    else if (address >= kFirstGsRegister && address <= kLastGsRegister)
    {
        device = nullptr;
    }

    return device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GsIoPage::Read
//
////////////////////////////////////////////////////////////////////////////////

Byte GsIoPage::Read (Word address)
{
    MemoryDevice  * device = FindDevice (address);



    return (device != nullptr) ? device->Read (address) : (Byte) 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GsIoPage::TryPeekIo
//
////////////////////////////////////////////////////////////////////////////////

bool GsIoPage::TryPeekIo (Word address, Byte & value)
{
    MemoryDevice  * device = FindDevice (address);



    value = 0;

    if (address == FpiClock::kSpeedRegister && m_clock != nullptr)
    {
        value = m_clock->GetSpeedRegister();
    }

    return (device != nullptr) ? device->TryPeekIo (address, value) : true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GsIoPage::Write
//
////////////////////////////////////////////////////////////////////////////////

void GsIoPage::Write (Word address, Byte value)
{
    MemoryDevice  * device = FindDevice (address);



    if (device != nullptr)
    {
        device->Write (address, value);
    }
}
