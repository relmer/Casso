#include "Pch.h"

#include "Shell/TextInterlaceSwitch.h"

#include "Core/JsonValue.h"
#include "Core/MachineConfig.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3Video.h"
#include "Machines/MachineDefinition.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TextInterlaceSwitch::IsPresent
//
////////////////////////////////////////////////////////////////////////////////

bool TextInterlaceSwitch::IsPresent (const std::string & machineId)
{
    const MachineDefinition  * definition = MachineDefinitions::Find (machineId);



    return definition != nullptr && definition->hasTextInterlaceSwitch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TextInterlaceSwitch::FindVideo
//
//  Null on a machine with no switch.
//
////////////////////////////////////////////////////////////////////////////////

Apple3Video * TextInterlaceSwitch::FindVideo (MachineHost & machine)
{
    Apple3System  * apple3 = machine.GetApple3();



    if (apple3 == nullptr || !IsPresent (machine.GetConfig().machineId))
    {
        return nullptr;
    }

    return &apple3->GetVideo();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TextInterlaceSwitch::IsOn
//
////////////////////////////////////////////////////////////////////////////////

bool TextInterlaceSwitch::IsOn (MachineHost & machine)
{
    const Apple3Video  * video = FindVideo (machine);



    return video != nullptr && video->IsInterlaced();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TextInterlaceSwitch::Set
//
////////////////////////////////////////////////////////////////////////////////

bool TextInterlaceSwitch::Set (MachineHost & machine, bool isOn)
{
    Apple3Video  * video = FindVideo (machine);



    if (video != nullptr)
    {
        video->SetInterlace (isOn);
    }

    return video != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TextInterlaceSwitch::Toggle
//
////////////////////////////////////////////////////////////////////////////////

void TextInterlaceSwitch::Toggle (MachineHost & machine, const Persist & persist)
{
    bool  isOn = !IsOn (machine);



    if (Set (machine, isOn))
    {
        persist (kPrefKey, isOn);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TextInterlaceSwitch::Restore
//
////////////////////////////////////////////////////////////////////////////////

void TextInterlaceSwitch::Restore (MachineHost & machine, const JsonValue * uiPrefs)
{
    bool  isOn     = false;
    bool  hasValue = uiPrefs != nullptr && uiPrefs->HasBool (kPrefKey, isOn);



    Set (machine, hasValue && isOn);
}
