#pragma once

#include "Pch.h"

#include "Devices/Disk/ExternalChangePolicy.h"
#include "Machines/Apple2/Common/Disk2Event.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText
//
//  The text of the disk log's cells for an event of a Disk II, a 3.5-inch
//  drive, or a hard disk.
//
////////////////////////////////////////////////////////////////////////////////

class DiskLogText
{
public:
    //  The count of a sector's bytes in its detail, and on each line of its
    //  hex dump.
    static constexpr size_t  kDetailBytes = 8;
    static constexpr size_t  kDumpBytes   = 16;

    static const wchar_t *               GetEventLabel  (const Disk2Event & event);
    static const wchar_t *               GetSeekLabel   () { return L"Seek"; }
    static std::vector<const wchar_t *>  GetEventLabels ();

    //  The drive an event is from. A change in a disk's file is from the drive the
    //  disk is in. The type is BlockDrive, Floppy35, or DriveSelect for a 5.25-inch
    //  drive, and the kind is a hard disk's.
    struct Drive
    {
        Disk2EventType   type = Disk2EventType::DriveSelect;
        BlockDeviceKind  kind = BlockDeviceKind::Scsi;
        int              unit = 0;      // -1 for no drive
    };

    static Drive         FindDrive     (const Disk2Event & event);

    //  "5.25-inch drive 1", "SCSI ID 6".
    static std::wstring  GetDrive      (const Disk2Event & event);

    //  A track and sector, "?" for one not read yet, the track of a step, or a
    //  block; empty for an event without a place.
    static std::wstring  GetLocation   (const Disk2Event & event);

    //  A number that sorts tracks and sectors in order, and blocks after them.
    static uint64_t      GetPlaceOrder (const Disk2Event & event);

    static std::wstring  GetDetail     (const Disk2Event & event, const std::vector<Byte> * bytes = nullptr);

    //  The path in the bytes of a row for a disk image's file, and whether an
    //  event's row is one: a change in it, or its disk going in or coming out.
    static std::wstring  GetFilePath   (const std::vector<Byte> * bytes);
    static bool          HasFilePath   (const Disk2Event & event);

    static std::wstring  GetHexDump    (const std::vector<Byte> & bytes);
    static std::wstring  FormatPlace   (int track, int sector);
    static std::wstring  FormatBlocks  (uint32_t first, uint32_t last);

private:
    //  The address or data field's track and sector.
    static bool             TryGetSector    (const Disk2Event & event, int & outTrack, int & outSector);
    static std::wstring     FormatTrack     (int quarterTrack);
    static std::wstring     FormatBytes     (size_t count, const std::vector<Byte> * bytes);
    static const wchar_t  * GetDisk2Label   (Disk2EventType type);
    static const wchar_t  * GetBlockLabel   (BlockDeviceOp op);
    static const wchar_t  * GetFloppyLabel  (Floppy35Op op);
    static std::wstring     GetFileDetail   (const Disk2Event::FilePayload & event, const std::vector<Byte> * bytes);
    static const wchar_t  * GetFileAction   (ChangeAction action);
    static std::wstring     GetBlockDetail  (const Disk2Event::BlockPayload & event, const std::vector<Byte> * bytes);
    static std::wstring     GetFloppyDetail (const Disk2Event::Floppy35Payload & event, const std::vector<Byte> * bytes);
};
