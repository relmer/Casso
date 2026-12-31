#include "Pch.h"

#include "Debugger/ProfileNames.h"
#include "Debugger/Reply.h"
#include "Debugger/SymbolDescriptions.h"
#include "Debugger/SymbolTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileNames::Set
//
////////////////////////////////////////////////////////////////////////////////

void ProfileNames::Set (ProfileData & data, const SymbolTable & symbols)
{
    SetRoutines     (data.routines,     symbols);
    SetTopAddresses (data.topAddresses, symbols);

    if (data.others.has_value())
    {
        SetRoutines     (data.others->routines,     symbols);
        SetTopAddresses (data.others->topAddresses, symbols);
    }

    for (ProfileAddressEntry & entry : data.addresses)
    {
        entry.symbol.clear();
        (void) symbols.TryFindRoutineAccessName (entry.address, entry.at, entry.symbol);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileNames::SetRoutines
//
////////////////////////////////////////////////////////////////////////////////

void ProfileNames::SetRoutines (std::vector<ProfileRoutineEntry> & ioRoutines, const SymbolTable & symbols)
{
    SymbolTableId  table = SymbolTableId::Main;
    std::string    label;



    for (ProfileRoutineEntry & entry : ioRoutines)
    {
        const char *  description = nullptr;



        if (entry.kind == RoutineKind::Procedure)
        {
            continue;
        }

        entry.symbol.clear();
        entry.description.clear();

        if (entry.kind != RoutineKind::Top && symbols.TryFindRoutineAccessName (entry.address, entry.GetAt(), entry.symbol))
        {
            //  A C function has no description: draw isn't the ROM's DRAW.
            description       = symbols.TryFindAccessName (entry.address, entry.GetAt(), label, table) ? SymbolDescriptions::Find (label) : nullptr;
            entry.description = (description != nullptr) ? description : "";
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileNames::SetTopAddresses
//
////////////////////////////////////////////////////////////////////////////////

void ProfileNames::SetTopAddresses (std::vector<ProfileAddressEntry> & ioAddresses, const SymbolTable & symbols)
{
    for (ProfileAddressEntry & entry : ioAddresses)
    {
        entry.symbol.clear();
        (void) symbols.TryFindNearestRoutineAccessName (entry.address, entry.at, kMaxBack, entry.symbol);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileNames::SetProcedures
//
////////////////////////////////////////////////////////////////////////////////

void ProfileNames::SetProcedures (ProfileData & data, const ProcedureNameFn & getName)
{
    SetProcedures (data.routines, getName);

    if (data.others.has_value())
    {
        SetProcedures (data.others->routines, getName);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileNames::SetProcedures
//
////////////////////////////////////////////////////////////////////////////////

void ProfileNames::SetProcedures (std::vector<ProfileRoutineEntry> & ioRoutines, const ProcedureNameFn & getName)
{
    for (ProfileRoutineEntry & entry : ioRoutines)
    {
        std::string  identifier = (entry.procedure != nullptr) ? getName (*entry.procedure) : std::string();



        if (!identifier.empty())
        {
            entry.symbol = std::move (identifier);
        }
    }
}
