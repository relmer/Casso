#pragma once

#include "DiskFieldKind.h"
#include "DiskMarkPattern.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk breakpoint types
//
//  What BPDISK was given, parsed in CassoCore so every mode's parser builds
//  the same value. A slot limits a breakpoint to that slot's Disk II card.
//  Without one, a breakpoint is for every card, and one with a drive for the
//  main card's drive.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskEvent
{
    SectorRead,
    AddressField,
    Head,
    WriteMode,
    WritePrologue,
    WriteBlocked,
    DosSector,
    ProDosBlock,
    RwtsCall,
    DriverCall,
    Motor,
    DriveSelect,
    Inserted,
    Ejected,
};

//  The values from Drive1 on are the drive numbers 1 to 4; drives 3 and 4 are
//  the Apple ///'s external drives.
enum class DiskDriveFilter
{
    Either,
    Drive1,
    Drive2,
    Drive3,
    Drive4,
};

enum class DiskHeadFilter
{
    Any,
    Range,
    Half,
};

//  Which way a DOS 3.3 sector or ProDOS block breakpoint watches the data:
//  read (the default), WRITTEN or EITHER.
enum class DiskSectorAccess
{
    Read,
    Written,
    Either,
};

enum class DiskMotorFilter
{
    Any,
    On,
    Off,
    Stopped,
};

enum class DiskMotorEvent
{
    On,
    Off,
    Stopped,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpec
//
//  The event and its filters. A track, sector or volume left out matches any;
//  the sector is physical for a sector read, an address field and a written
//  prologue, logical for a DOS sector, and the IOB's for an RWTS call. A T
//  range is stored as its whole tracks' quarter tracks with isWholeTracks set,
//  so only positions that are a multiple of four match. Custom marks replace
//  the standard ones for this breakpoint, and format is the length of a data
//  field after custom address marks; with the standard marks the length
//  follows from each field's prologue.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskBreakSpec
{
    static constexpr int  kMaxQuarterTrack = 139;
    static constexpr int  kMaxDriveNumber  = 4;

    //  The drive number a filter specifies, 1 to 4, or 0 for either drive.
    static int  GetDriveNumber (DiskDriveFilter filter) { return (int) filter; }

    //  The filter for a drive number; 0, or a number outside 1 to 4, is either drive.
    static DiskDriveFilter  GetDriveFilter (int number) { return (number >= 1 && number <= kMaxDriveNumber) ? (DiskDriveFilter) number : DiskDriveFilter::Either; }

    DiskEvent                       event          = DiskEvent::SectorRead;
    std::optional<int>              slot;                                   // the card's slot, 1 to 7
    DiskDriveFilter                 drive          = DiskDriveFilter::Either;
    std::optional<Byte>             track;
    std::optional<Byte>             sector;
    std::optional<Byte>             volume;
    std::optional<Word>             block;
    DiskHeadFilter                  head           = DiskHeadFilter::Any;
    int                             qtFirst        = 0;
    int                             qtLast         = kMaxQuarterTrack;
    bool                            isWholeTracks  = false;
    DiskMotorFilter                 motor          = DiskMotorFilter::Any;
    std::optional<Byte>             command;
    DiskSectorAccess                access         = DiskSectorAccess::Read;   // DOS and BLOCK: WRITTEN or EITHER
    bool                            isPassed       = false;     // PASSED: every data field read in full counts
    bool                            isBadChecksum  = false;     // BADSUM
    bool                            isWrongTrack   = false;     // WRONGTRACK
    bool                            isBump         = false;     // BUMP
    bool                            isEvery        = false;     // EVERY, on SELECT
    std::optional<DiskMarkPattern>  addressMarks;
    std::optional<DiskMarkPattern>  dataMarks;
    DiskFieldKind                   format         = DiskFieldKind::Sixteen;

    bool  operator== (const DiskBreakSpec & other) const = default;
};
