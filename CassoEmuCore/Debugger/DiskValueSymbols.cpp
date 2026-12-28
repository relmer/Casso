#include "Pch.h"

#include "Debugger/DiskValueSymbols.h"
#include "Debugger/IDebugTarget.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Machines/Apple2/Common/Disk2NibbleRecord.h"





static constexpr const char *  s_kDiskValues[] =
{
    "DISK.DRIVE",   "DISK.QTRACK",    "DISK.QTRACK1",  "DISK.QTRACK2",
    "DISK.QTRACK3", "DISK.QTRACK4",
    "DISK.MOTOR",   "DISK.WRITING",   "DISK.PROTECTED", "DISK.INSERTED",
    "DISK.ADDR.TRACK", "DISK.ADDR.SECTOR", "DISK.ADDR.VOLUME",
    "DISK.ATRACK",  "DISK.ASECTOR",   "DISK.AVOLUME",
};

static constexpr int     kDrive3       = 2;
static constexpr int     kDrive4       = 3;
static constexpr Byte    kPrologue[]   = { 0xD5, 0xAA };
static constexpr Byte    kAddress16    = 0x96;
static constexpr Byte    kAddress13    = 0xB5;
static constexpr size_t  kFieldLength  = 11;      // the prologue and four 4-and-4 pairs





////////////////////////////////////////////////////////////////////////////////
//
//  DiskValueSymbols::IsDiskValue
//
////////////////////////////////////////////////////////////////////////////////

bool DiskValueSymbols::IsDiskValue (const std::string & name)
{
    std::string  upper = ToUpper (name);



    return std::ranges::any_of (s_kDiskValues, [&] (const char * value) { return upper == value; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskValueSymbols::TryResolve
//
////////////////////////////////////////////////////////////////////////////////

bool DiskValueSymbols::TryResolve (const std::string & name, const IDebugTarget & target, int bay, Word & value)
{
    DebugDiskState  state;
    std::string     upper    = ToUpper (name);
    bool            isKnown  = IsDiskValue (name) && target.TryGetDiskState (bay, state);
    int             drive    = state.selectedDrive;
    AddressField    field;



    if (!isKnown || (upper == "DISK.QTRACK3" && state.driveCount <= kDrive3) || (upper == "DISK.QTRACK4" && state.driveCount <= kDrive4))
    {
        return false;
    }

    //  The address field's values; DISK.ATRACK and the others are older
    //  words for them.
    if      (upper == "DISK.ADDR.TRACK")  { upper = "DISK.ATRACK";  }
    else if (upper == "DISK.ADDR.SECTOR") { upper = "DISK.ASECTOR"; }
    else if (upper == "DISK.ADDR.VOLUME") { upper = "DISK.AVOLUME"; }

    if (upper.starts_with ("DISK.A"))
    {
        field = FindLastAddressField (target, bay, drive);
    }

    if      (upper == "DISK.DRIVE")     { value = (Word) (drive + 1);                     }
    else if (upper == "DISK.QTRACK")    { value = (Word) state.quarterTrack[drive];       }
    else if (upper == "DISK.QTRACK1")   { value = (Word) state.quarterTrack[0];           }
    else if (upper == "DISK.QTRACK2")   { value = (Word) state.quarterTrack[1];           }
    else if (upper == "DISK.QTRACK3")   { value = (Word) state.quarterTrack[kDrive3];     }
    else if (upper == "DISK.QTRACK4")   { value = (Word) state.quarterTrack[kDrive4];     }
    else if (upper == "DISK.MOTOR")     { value = state.isMotorOn ? 1 : 0;                }
    else if (upper == "DISK.WRITING")   { value = state.isWriteMode ? 1 : 0;              }
    else if (upper == "DISK.PROTECTED") { value = state.isProtected[drive] ? 1 : 0;       }
    else if (upper == "DISK.INSERTED")  { value = state.hasDisk[drive] ? 1 : 0;           }
    else if (upper == "DISK.ATRACK")    { value = field.track;                            }
    else if (upper == "DISK.ASECTOR")   { value = field.sector;                           }
    else                                { value = field.volume;                           }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskValueSymbols::FindLastAddressField
//
//  The record read backward, the drive's own reads only: the latest
//  prologue whose eight nibbles after it decode to a volume, track and
//  sector whose exclusive or equals the checksum.
//
////////////////////////////////////////////////////////////////////////////////

DiskValueSymbols::AddressField DiskValueSymbols::FindLastAddressField (const IDebugTarget & target, int bay, int drive)
{
    const Disk2NibbleRecord  * record = target.GetDiskRecord (bay);
    Byte                       wanted = Disk2NibbleRecord::GetDriveFlags (drive);
    std::vector<Byte>          nibbles;
    AddressField               found;
    uint64_t                   first  = (record != nullptr) ? record->GetCount() - record->GetSize() : 0;
    uint64_t                   index  = (record != nullptr) ? record->GetCount() : 0;



    //  The drive's reads, latest first.
    while (index > first)
    {
        const Disk2NibbleRecord::Entry  & entry = record->GetEntry (--index);



        if ((entry.flags & (Disk2NibbleRecord::kDrive2 | Disk2NibbleRecord::kDrive3Or4 | Disk2NibbleRecord::kWritten)) == wanted)
        {
            nibbles.push_back (entry.nibble);
        }
    }

    std::ranges::reverse (nibbles);

    for (size_t at = nibbles.size(); at >= kFieldLength && found.track == kNoField; at--)
    {
        size_t  start    = at - kFieldLength;
        bool    isMark   = nibbles[start] == kPrologue[0] && nibbles[start + 1] == kPrologue[1] &&
                           (nibbles[start + 2] == kAddress16 || nibbles[start + 2] == kAddress13);
        Byte    volume   = DiskFieldFormat::Decode44 (nibbles[start + 3],  nibbles[start + 4]);
        Byte    track    = DiskFieldFormat::Decode44 (nibbles[start + 5],  nibbles[start + 6]);
        Byte    sector   = DiskFieldFormat::Decode44 (nibbles[start + 7],  nibbles[start + 8]);
        Byte    checksum = DiskFieldFormat::Decode44 (nibbles[start + 9],  nibbles[start + 10]);



        if (isMark && (volume ^ track ^ sector) == checksum)
        {
            found = { volume, track, sector };
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskValueSymbols::GetCardSlots
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> DiskValueSymbols::GetCardSlots (const IDebugTarget & target)
{
    std::vector<int>  slots;
    DebugDiskState    state;



    for (int bay : target.GetDiskBays())
    {
        if (target.TryGetDiskState (bay, state))
        {
            slots.push_back (state.slot);
        }
    }

    return slots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskValueSymbols::ToUpper
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskValueSymbols::ToUpper (const std::string & name)
{
    std::string  upper = name;



    std::ranges::transform (upper, upper.begin(), [] (char ch) { return (char) toupper ((unsigned char) ch); });
    return upper;
}
