#pragma once

#include "Pch.h"

#include "Audio/IDriveAudioEventSink.h"
#include "Devices/BlockDevice/BlockDeviceEvent.h"
#include "Devices/Floppy35/Floppy35Event.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EventCategory
//
//  Tags a Disk2Event ring entry as a controller-side event or an
//  audio-side event so the UI-thread formatter routes to the right
//  detail template (FR-023). Stays uint8_t to keep Disk2Event at 24
//  bytes total.
//
////////////////////////////////////////////////////////////////////////////////

enum class EventCategory : uint8_t
{
    Controller = 0,
    Audio      = 1,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2EventType
//
//  Concrete event identifier. Controller-side and audio-side event
//  types share one enum so the consumer can switch on a single field;
//  the EventCategory tag tells the formatter which sub-table to use
//  for the Detail column.
//
//  EventsLost is a UI-thread synthetic entry inserted by the projection
//  helper when the producer's overflow counter is non-zero on drain
//  (FR-010). It never originates from the controller or audio side.
//
////////////////////////////////////////////////////////////////////////////////

enum class Disk2EventType : uint8_t
{
    // Controller-side
    MotorCommandOn      = 0,
    MotorEngaged        = 1,
    MotorCommandOff     = 2,
    MotorDisengaged     = 3,
    HeadStep            = 4,
    HeadBump            = 5,
    AddrMark            = 6,
    DataRead            = 7,
    DataWrite           = 8,
    DriveSelect         = 9,
    DiskInserted        = 10,
    DiskEjected         = 11,
    EventsLost          = 12,   // synthetic; producer-side overflow marker

    // Audio-side
    AudioStarted        = 13,
    AudioRestarted      = 14,
    AudioContinued      = 15,
    AudioSilent         = 16,
    AudioLoopStarted    = 17,
    AudioLoopStopped    = 18,

    // Controller-side, added after the audio events
    ReadStall           = 19,   // payload.bump.atQt is the head's quarter track
    AddrChecksumError   = 20,   // payload.addrMark, as the field decoded
    DataChecksumError   = 21,   // payload.dataMark
    DataCutOff          = 22,   // payload.addrMark: the address field the data field followed, -1 for none
    DataNoAddress       = 23,   // payload.dataMark, its track, sector and volume -1
    WriteProtected      = 24,   // no payload

    // Other drives, in the disk log with the Disk II's events
    BlockDrive          = 25,   // payload.block: a hard disk's, ProFile's, or SmartPort device's
    Floppy35            = 26,   // payload.floppy35
    FileChanged         = 27,   // payload.file, and the image file's path in the row's bytes
};





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Event
//
//  Single ring-buffer entry. Fixed-size POD; the SPSC ring stores these
//  by value in a contiguous power-of-two array. Layout (24 bytes total
//  on the v145 toolchain):
//
//      offset 0  : EventCategory   category   (uint8_t)
//      offset 1  : Disk2EventType type       (uint8_t)
//      offset 2  : int8_t          drive      (0-based; -1 == n/a)
//      offset 3  : uint8_t         slot       (the card's; 0 == n/a)
//      offset 4  : uint32_t        reserved2  (alignment padding for cycle)
//      offset 8  : uint64_t        cycle      (CPU cycle snapshot)
//      offset 16 : payload union              (12 bytes max)
//
//  Spec-006 bug fix: `drive` is the controller's active-drive index
//  at the moment the event fired, stamped by the IDisk2EventSink
//  implementation (which tracks DriveSelect transitions). It is the
//  fall-through source for the Debug dialog's Drive column when the
//  per-payload variant doesn't already carry one (motor, head step,
//  head bump, address mark, data mark). -1 means "no drive context"
//  (only used for the synthetic EventsLost marker).
//
//  Payload variants are tagged implicitly by `type`. The consumer
//  picks the correct union member based on `type` at format time;
//  there is no runtime tagged-union check (the producer is trusted
//  to write the variant matching the type).
//
//  The static_assert at the bottom of this header is normative: any
//  future enlargement of the payload MUST be accompanied by a
//  documented relaxation of the size bound and a benchmark of the
//  ring's memory footprint (4096 * sizeof(Disk2Event)).
//
////////////////////////////////////////////////////////////////////////////////

struct Disk2Event
{
    struct StepPayload
    {
        int                 prevQt;
        int                 newQt;
    };

    struct BumpPayload
    {
        int                 atQt;
    };

    struct AddrMarkPayload
    {
        int                 track;
        int                 sector;
        int                 volume;
    };

    struct DataMarkPayload
    {
        int                 track;
        int                 sector;
        int                 volume;
        int                 byteCount;
    };

    struct DrivePayload
    {
        int                 drive;
    };

    struct LostPayload
    {
        uint32_t            count;
    };

    struct AudioPayload
    {
        SoundKind           kind;     // 1 byte
        SilentReason        reason;   // 1 byte (only meaningful for AudioSilent)
        uint16_t            pad;      // alignment
        int                 drive;    // 4 bytes
    };

    struct BlockPayload
    {
        uint32_t            block;    // the first
        uint16_t            count;
        uint8_t             unit;
        BlockDeviceKind     kind;
        BlockDeviceOp       op;
        uint8_t             result;   // the device's error code, 0 for success
    };

    struct Floppy35Payload
    {
        Floppy35Op          op;
        uint8_t             track;
        uint8_t             side;
        uint8_t             sector;
    };

    struct FilePayload
    {
        uint64_t            modified;   // the file's time, a FILETIME, or 0
        uint8_t             action;     // a ChangeAction
        Disk2EventType      drive;      // Floppy35 or BlockDrive, or any other type for a 5.25-inch drive
        BlockDeviceKind     kind;       // for a BlockDrive
        uint8_t             unit;       // for a BlockDrive
    };

    union Payload
    {
        StepPayload         step;
        BumpPayload         bump;
        AddrMarkPayload     addrMark;
        DataMarkPayload     dataMark;
        DrivePayload        drive;
        LostPayload         lost;
        AudioPayload        audio;
        BlockPayload        block;
        Floppy35Payload     floppy35;
        FilePayload         file;
    };

    EventCategory           category;
    Disk2EventType          type;
    int8_t                  drive;
    uint8_t                 slot;
    uint32_t                reserved2;
    uint64_t                cycle;
    Payload                 payload;

    //  Whether the event is from a drive other than a Disk II's.
    bool  IsOtherDrive () const { return type == Disk2EventType::BlockDrive || type == Disk2EventType::Floppy35; }
};

static_assert (sizeof (Disk2Event) <= 32,
               "Disk2Event must stay <= 32 bytes (NFR-003 ring footprint). "
               "Tasks.md T002 target was 24 bytes, but 8-byte alignment for "
               "cycle (uint64_t) plus the 12-byte payload union pads to 32. "
               "4096 * 32 = 128 KiB ring is still well within budget.");
