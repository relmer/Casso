#pragma once

#include "Pch.h"

class Apple3Video;
class JsonValue;
class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  TextInterlaceSwitch
//
//  The Apple /// Plus's text interlace switch: its position in the running
//  machine's video, and the machine pref it is saved in. The switch on the
//  desk's machine and the Machine tab in Settings both use it. On any other machine there is no
//  switch, so a read is off and a change does nothing.
//
////////////////////////////////////////////////////////////////////////////////

class TextInterlaceSwitch
{
public:
    static constexpr const char  * kPrefKey = "textInterlace";

    using Persist = std::function<void (const char * key, bool isOn)>;

    static bool  IsPresent (const std::string & machineId);
    static bool  IsOn      (MachineHost & machine);

    //  Returns whether the machine has the switch.
    static bool  Set       (MachineHost & machine, bool isOn);

    static void  Toggle    (MachineHost & machine, const Persist & persist);

    //  Restores the saved position; no prefs or no key is off.
    static void  Restore   (MachineHost & machine, const JsonValue * uiPrefs);

private:
    static Apple3Video  * FindVideo (MachineHost & machine);
};
