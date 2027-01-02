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
    SymbolTableId  table = SymbolTableId::Main;
    std::string    label;



    for (ProfileRoutineEntry & entry : data.routines)
    {
        const char *  description = nullptr;

        entry.symbol.clear();
        entry.description.clear();

        if (entry.kind != RoutineKind::Top && symbols.TryFindRoutineAccessName (entry.address, entry.GetAt(), entry.symbol))
        {
            //  A C function has no description: draw isn't the ROM's DRAW.
            description       = symbols.TryFindAccessName (entry.address, entry.GetAt(), label, table) ? SymbolDescriptions::Find (label) : nullptr;
            entry.description = (description != nullptr) ? description : "";
        }
    }

    for (ProfileAddressEntry & entry : data.addresses)
    {
        entry.symbol.clear();
        (void) symbols.TryFindRoutineAccessName (entry.address, entry.at, entry.symbol);
    }

    for (ProfileAddressEntry & entry : data.topAddresses)
    {
        entry.symbol.clear();
        (void) symbols.TryFindNearestRoutineAccessName (entry.address, entry.at, kMaxBack, entry.symbol);
    }
}
