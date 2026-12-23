#pragma once

#include "Pch.h"

class MachineHost;
struct MachineConfig;
struct MachineStateContents;
struct MachineStateError;





////////////////////////////////////////////////////////////////////////////////
//
//  StateLoadCheck
//
//  Whether a machine state loads, found by loading it into a machine built for
//  the check. That machine has no disk image files and no output, so a state
//  that doesn't load changes nothing.
//
////////////////////////////////////////////////////////////////////////////////

class StateLoadCheck
{
public:
    //  config is for the machine the state is loaded into, with the cards in
    //  the state. running is that machine when it is already open, and null
    //  when it is built for the load. outError has the reason for a failure.
    static HRESULT  Run (const MachineConfig & config, const MachineStateContents & contents, const MachineHost * running, MachineStateError & outError);

private:
    static MachineConfig         RemoveImages  (const MachineConfig & config);
    static void                  RemoveImages  (std::vector<struct PortConfig> & ports);
    static MachineStateContents  RemoveFiles   (const MachineStateContents & contents);
    static HRESULT               Load          (MachineHost & machine, const MachineStateContents & contents, MachineStateError & outError);
};
