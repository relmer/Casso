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



    for (ProfileRoutineEntry & entry : data.routines)
    {
        const char *  description = nullptr;

        entry.symbol.clear();
        entry.description.clear();

        if (entry.kind != RoutineKind::Top && symbols.TryFindAccessName (entry.address, entry.GetAt(), entry.symbol, table))
        {
            description       = SymbolDescriptions::Find (entry.symbol);
            entry.description = (description != nullptr) ? description : "";
        }
    }

    for (ProfileAddressEntry & entry : data.addresses)
    {
        entry.symbol.clear();
        (void) symbols.TryFindAccessName (entry.address, entry.at, entry.symbol, table);
    }

    for (ProfileAddressEntry & entry : data.topAddresses)
    {
        entry.symbol.clear();
        (void) symbols.TryFindNearestAccessName (entry.address, entry.at, kMaxBack, entry.symbol);
    }
}
