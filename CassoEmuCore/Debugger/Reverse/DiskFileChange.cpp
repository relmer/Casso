#include "Pch.h"

#include "Debugger/Reverse/DiskFileChange.h"
#include "Debugger/Reverse/InputJournal.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileChange::Write
//
//  The type of drive is in the high bits of the value, the drive in the low
//  ones.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileChange::Write (InputRecord & outRecord) const
{
    outRecord.kind   = InputKind::DiskFileChanged;
    outRecord.value  = static_cast<Byte> ((static_cast<int> (type) << kTypeShift) | (drive & kDriveMask));
    outRecord.detail = static_cast<uint16_t> (action);
    outRecord.SetDiskBay (slot);

    outRecord.payload.assign (sizeof (modified), '\0');
    memcpy (outRecord.payload.data(), &modified, sizeof (modified));
    outRecord.payload += path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileChange::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFileChange::TryRead (const InputRecord & record, DiskFileChange & outChange)
{
    if (record.kind != InputKind::DiskFileChanged || record.payload.size() < sizeof (outChange.modified))
    {
        return false;
    }

    outChange.type   = static_cast<DiskLoad::Drive> (record.value >> kTypeShift);
    outChange.slot   = record.GetDiskBay();
    outChange.drive  = record.value & kDriveMask;
    outChange.action = static_cast<ChangeAction> (record.detail & InputRecord::kDiskFlagMask);
    outChange.path   = record.payload.substr (sizeof (outChange.modified));

    memcpy (&outChange.modified, record.payload.data(), sizeof (outChange.modified));

    return true;
}
