#include "Pch.h"

#include "ComponentRegistry.h"
#include "MachineConfig.h"
#include "../Devices/RamDevice.h"
#include "../Devices/RomDevice.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"
#include "../Devices/Acia6551.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/Floppy35/Apple35ControllerCard.h"
#include "Devices/Floppy35/LironCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Machines/Apple2/Common/Z80Card.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Register
//
////////////////////////////////////////////////////////////////////////////////

void ComponentRegistry::Register (const string & typeName, FactoryFunc factory)
{
    m_factories[typeName] = move (factory);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> ComponentRegistry::Create (
    const string & typeName,
    const DeviceConfig & config,
    MemoryBus & bus) const
{
    auto  it = m_factories.find (typeName);



    // Null for an unregistered type name; the caller reports it against the
    // machine config that named it.
    return (it != m_factories.end()) ? it->second (config, bus)
                                     : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRegistered
//
////////////////////////////////////////////////////////////////////////////////

bool ComponentRegistry::IsRegistered (const string & typeName) const
{
    return m_factories.find (typeName) != m_factories.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRegisteredTypes
//
////////////////////////////////////////////////////////////////////////////////

vector<string> ComponentRegistry::GetRegisteredTypes() const
{
    vector<string>  types;



    for (const auto & pair : m_factories)
    {
        types.push_back (pair.first);
    }

    return types;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterBuiltinDevices
//
//  Placeholder — populated in later phases as device classes are implemented.
//
////////////////////////////////////////////////////////////////////////////////

void ComponentRegistry::RegisterBuiltinDevices (ComponentRegistry & registry)
{
    registry.Register ("apple2-family-keyboard",      AppleKeyboard::Create);
    registry.Register ("apple2e-family-keyboard",     Apple2eKeyboard::Create);
    registry.Register ("apple2-family-speaker",       AppleSpeaker::Create);
    registry.Register ("apple2-family-softswitches",  AppleSoftSwitchBank::Create);
    registry.Register ("apple2-family-gameport",      AppleGamePort::Create);
    registry.Register ("apple2-family-cassette",      CassettePort::Create);
    registry.Register ("apple2e-family-softswitches", Apple2eSoftSwitchBank::Create);
    registry.Register ("language-card",        LanguageCard::Create);
    registry.Register ("disk-ii",              Disk2Controller::Create);
    registry.Register ("acia-6551",            Acia6551::Create);
    registry.Register ("parallel-printer",     PrinterCard::Create);
    registry.Register ("mockingboard",         MockingboardCard::Create);
    registry.Register ("mockingboard-c",       MockingboardCard::CreateSpeech);
    registry.Register ("super-serial-card",    SuperSerialCard::Create);
    registry.Register (kpszAppleScsiCardDevice, AppleScsiCard::Create);
    registry.Register (kpszProFileCardDevice,   ProFileCard::Create);
    registry.Register (kpszApple35CardDevice,   Apple35ControllerCard::Create);
    registry.Register (kpszLironCardDevice,     LironCard::Create);
    registry.Register (kpszSiderCardDevice,     SiderCard::Create);
    registry.Register ("uthernet2",            UthernetCard::Create);
    registry.Register (kpszMemoryExpansionDevice, MemoryExpansionCard::Create);
    registry.Register (kpszRamWorksDevice,     RamWorksCard::Create);
    registry.Register (kpszThunderClockDevice, ThunderClockCard::Create);
    registry.Register (kpszSoftCardDevice,     Z80Card::Create);
}
