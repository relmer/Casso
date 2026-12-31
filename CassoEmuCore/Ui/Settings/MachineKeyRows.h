#pragma once

#include "Pch.h"

#include "Shell/Input/MachineKeys.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineKeyRow
//
//  A PC key that can't be changed, and the machine's key or action for it.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineKeyRow
{
    std::wstring  pcKey;
    std::wstring  appleKey;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineKeyRows
//
//  The fixed keys of a machine for the Keyboard page. A key the machine doesn't
//  have has no row, and nor does a PC key with the same name as its Apple key.
//
////////////////////////////////////////////////////////////////////////////////

class MachineKeyRows
{
public:
    static std::vector<MachineKeyRow>  Build (const MachineKeyFacts & machine, const MachineKeys & keys);
};
