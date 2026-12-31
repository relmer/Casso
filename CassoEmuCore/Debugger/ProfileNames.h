#pragma once

#include "Pch.h"

class  SymbolTable;
struct PascalPosition;
struct ProfileAddressEntry;
struct ProfileData;
struct ProfileRoutineEntry;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileNames
//
//  The symbols in a profile: each routine's, with its description, each
//  listed address's, and the nearest one at or before each of Top level's
//  hottest addresses. They can be set again on a finished profile, since its
//  addresses are what was counted, so symbols loaded later appear in a
//  profile built before them.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileNames
{
public:
    static void  Set (ProfileData & data, const SymbolTable & symbols);

    //  The identifiers of the Pascal procedures in a profile. A procedure has
    //  the one it had when the function returns an empty one.
    using ProcedureNameFn = std::function<std::string (const PascalPosition & procedure)>;
    static void  SetProcedures (ProfileData & data, const ProcedureNameFn & getName);

    //  How far before one of Top level's addresses its symbol can be.
    static constexpr Word  kMaxBack = 64;

private:
    static void  SetRoutines     (std::vector<ProfileRoutineEntry> & ioRoutines,    const SymbolTable & symbols);
    static void  SetTopAddresses (std::vector<ProfileAddressEntry> & ioAddresses,   const SymbolTable & symbols);
    static void  SetProcedures   (std::vector<ProfileRoutineEntry> & ioRoutines,    const ProcedureNameFn & getName);
};
