#pragma once

#include "Pch.h"

struct MachineConfig;
struct PortConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryMachine
//
//  The temporary copy of a saved machine: made without the disk images
//  attached to the saved one, and made again when a settings change rebuilds
//  it.
//
////////////////////////////////////////////////////////////////////////////////

class TemporaryMachine
{
public:
    //  A copy with every hard disk, SmartPort and 3.5-inch drive empty.
    static MachineConfig  MakeCopy         (const MachineConfig & saved);

    //  The cards for a rebuild, as MachineCards::Write has them: the running
    //  copy's, with each slot or port whose card changed in settings since the
    //  copy was made taken from settings.
    static HRESULT        ChooseCards      (const MachineConfig & running, const std::string & settingsCards, std::string & outCards);

    //  Marks a config loaded with those cards as temporary, as the running copy
    //  is. A disk image is removed when only the saved machine has it, and for
    //  a state load, when the running copy doesn't have it.
    static void           CompleteRebuild  (const MachineConfig & running, const std::string & settingsCards, bool isStateLoad, MachineConfig & ioConfig);

private:
    static void         RemoveImages  (const std::string & savedCards, const std::string & runningCards, std::vector<PortConfig> & ports);
    static std::string  WriteSlot     (const struct SlotConfig & slot);
};
