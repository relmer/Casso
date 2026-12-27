#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/FieldLocator.h"

class Disk2NibbleEngine;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures
//
//  In-memory disks, DOS sector writes to them, and checks of what reads
//  afterward. For any image format that loads one track byte as 8 cells.
//
////////////////////////////////////////////////////////////////////////////////

class GuestWriteFixtures
{
public:
    //  An image format's file bytes to tracks and back.
    struct TrackCodec
    {
        HRESULT  (* load)      (const vector<Byte> & raw, DiskImage & out);
        HRESULT  (* serialize) (const DiskImage & img, const vector<Byte> & sourceBytes, vector<Byte> & out);
    };

    //  The sync a DOS write puts before a data field.
    struct GuestWrite
    {
        DiskFieldKind  kind;
        int            syncCount;
        int            syncCells;
    };

    //  The DOS 3.2 run takes the cells of nine 8-cell gap nibbles, so its field
    //  starts and ends on a byte boundary. The DOS 3.3 run is 50 cells, so its
    //  field starts and ends off one.
    static constexpr GuestWrite  kDos32Write    = { DiskFieldKind::Thirteen, 8, 9 };
    static constexpr GuestWrite  kDos33Write    = { DiskFieldKind::Sixteen,  5, 10 };
    static constexpr int         kRewriteCycles = 4;
    static constexpr int         kDriveTrack    = 17;
    static constexpr Byte        kDriveSector   = 0;

    static vector<Byte>          MakeThirteenSectorBytes        ();
    static vector<Byte>          MakeSixteenSectorBytes         ();
    static void                  AssertThirteenSectorDiskReads  (const DiskImage & img, const vector<Byte> & expected);
    static void                  AssertSixteenSectorDiskReads   (const DiskImage & img, const vector<Byte> & expected);
    static void                  AssertEveryByteIsANibble       (const DiskImage & img);

    static vector<LocatedField>  LocateFields                   (const DiskImage & img, int track);
    static const LocatedField &  FindAddress                    (const vector<LocatedField> & fields, DiskFieldKind kind, Byte sector);
    static size_t                GetWriteStart                  (const DiskImage             &  img,
                                                                 int                            track,
                                                                 const vector<LocatedField>  &  fields,
                                                                 DiskFieldKind                  kind,
                                                                 Byte                           sector);
    static vector<Byte>          GetNextSectorBytes             (const DiskImage             &  img,
                                                                 int                            track,
                                                                 const vector<LocatedField>  &  fields,
                                                                 DiskFieldKind                  kind,
                                                                 Byte                           sector);

    //  Writes straight to the track's bits.
    static void                  WriteGuestSector               (DiskImage                   &  img,
                                                                 int                            track,
                                                                 const vector<LocatedField>  &  fields,
                                                                 const GuestWrite            &  write,
                                                                 Byte                           sector,
                                                                 std::span<const Byte>          bytes);
    static void                  RewriteSectorOnEveryMount      (const TrackCodec            &  codec,
                                                                 vector<Byte>                &  file,
                                                                 std::span<Byte>                sectorBytes,
                                                                 int                            track,
                                                                 const GuestWrite            &  write,
                                                                 Byte                           sector,
                                                                 int                            cycles);

    //  Writes through the drive.
    static void                  InsertAt                       (Disk2NibbleEngine & drive, DiskImage & img, int quarterTrack);
    static void                  InsertInDrive                  (Disk2NibbleEngine & drive, DiskImage & img, int track);
    static void                  LatchGuestNibble               (Disk2NibbleEngine & drive, Byte nibble, int cells);
    static void                  LatchGuestSector               (Disk2NibbleEngine           &  drive,
                                                                 size_t                         startCell,
                                                                 const GuestWrite            &  write,
                                                                 std::span<const Byte>          bytes,
                                                                 size_t                         nibbleCount = SIZE_MAX);

    static bool                  HasSequence                    (const vector<Byte> & nibbles, std::span<const Byte> sequence);
    static void                  CheckNextSectorAfterGuestWrite (const TrackCodec            &  codec,
                                                                 const vector<Byte>          &  file,
                                                                 const GuestWrite            &  write,
                                                                 size_t                         sectorsPerTrack,
                                                                 bool                           isOneMount,
                                                                 int                            slotsPerTrack = 1);
    static std::map<Byte, vector<Byte>>  ReadTrackSectors       (const DiskImage & img, int track);

private:
    static size_t                        GetFirstDifference (const vector<Byte> & expected, const vector<Byte> & actual);
    static uint32_t                      GetGapAfterSector  (const vector<LocatedField> & fields, uint32_t cellCount, DiskFieldKind kind, Byte sector);
    static vector<Byte>                  MakeDataField      (DiskFieldKind kind, std::span<const Byte> bytes);
    static void                          WriteGuestNibble   (DiskImage & img, int track, size_t & bitPos, Byte nibble, int cells);
    static vector<Byte>                  ReadFromDrive      (Disk2NibbleEngine & drive, size_t cells);
};
