#include "Pch.h"

#include "Debugger/Reverse/DiskLoad.h"
#include "Debugger/Reverse/InputJournal.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLoad::GetDetail
//
//  The slot in the high byte, then the type, and whether the disk went in.
//
////////////////////////////////////////////////////////////////////////////////

uint16_t DiskLoad::GetDetail() const
{
    return static_cast<uint16_t> ((slot << kSlotShift) | (static_cast<int> (type) << kTypeShift) | (isLoaded ? kLoaded : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLoad::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool DiskLoad::TryRead (const InputRecord & record, DiskLoad & outLoad)
{
    if (record.kind != InputKind::DiskLoaded)
    {
        return false;
    }

    outLoad.type     = static_cast<Drive> ((record.detail >> kTypeShift) & kTypeMask);
    outLoad.slot     = record.detail >> kSlotShift;
    outLoad.drive    = record.value;
    outLoad.isLoaded = (record.detail & kLoaded) != 0;
    outLoad.path     = record.payload;

    return true;
}
