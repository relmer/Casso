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

    //  The quarter track half a track past the drive track.
    static constexpr int         kHalfTrack     = kDriveTrack * DiskImage::kQuarterTracksPerWholeTrack + DiskImage::kQuarterTracksPerWholeTrack / 2;

    //  The quarter tracks of MakeFluxAndHalfTrackWoz: a flux track, and a half
    //  track with cells on it and on the whole tracks beside it.
    static constexpr int         kWozFluxQt     = 4;
    static constexpr int         kWozHalfQt     = 18;

    static vector<Byte>          MakeFluxAndHalfTrackWoz        (Byte fill);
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

    //  The rest of a sector whose first `firstNibble` nibbles are written.
    static void                  LatchRestOfSector              (Disk2NibbleEngine           &  drive,
                                                                 const GuestWrite            &  write,
                                                                 std::span<const Byte>          bytes,
                                                                 size_t                         firstNibble);
    static void                  StartWrite                     (Disk2NibbleEngine & drive, DiskImage & img, int quarterTrack);
    static void                  AssertSameTracks               (const DiskImage & expected, const DiskImage & actual);
    static bool                  HasSequence                    (const vector<Byte> & nibbles, std::span<const Byte> sequence);
    static void                  CheckNextSectorAfterGuestWrite (const TrackCodec            &  codec,
                                                                 const vector<Byte>          &  file,
                                                                 const GuestWrite            &  write,
                                                                 size_t                         sectorsPerTrack,
                                                                 bool                           isOneMount,
                                                                 int                            slotsPerTrack = 1);
    static void                  CheckTracksBesideHalfTrack     (const TrackCodec            &  codec,
                                                                 const vector<Byte>          &  file,
                                                                 const GuestWrite            &  write,
                                                                 size_t                         sectorsPerTrack,
                                                                 int                            slotsPerTrack = 1);
    static void                  CheckHalfTrackBesideWholeTrack (const TrackCodec            &  codec,
                                                                 const vector<Byte>          &  file,
                                                                 const GuestWrite            &  write,
                                                                 int                            slotsPerTrack = 1);
    static void                  WriteAtQuarterTrack            (DiskImage                   &  img,
                                                                 int                            quarterTrack,
                                                                 size_t                         startCell,
                                                                 const GuestWrite            &  write,
                                                                 std::span<const Byte>          bytes);
    static size_t                GetWriteLength                 (const GuestWrite & write, std::span<const Byte> bytes);
    static size_t                AssertLosesOnlyWhatIsErased    (const DiskImage             &  before,
                                                                 DiskImage                   &  mounted,
                                                                 const DiskImage             *  reloaded,
                                                                 int                            quarterTrack,
                                                                 size_t                         first,
                                                                 size_t                         count,
                                                                 const std::wstring          &  label);
    static std::map<Byte, vector<Byte>>  ReadTrackSectors       (const DiskImage & img, int track);

private:
    static size_t                        GetFirstDifference (const vector<Byte> & expected, const vector<Byte> & actual);
    static uint32_t                      GetGapAfterSector  (const vector<LocatedField> & fields, uint32_t cellCount, DiskFieldKind kind, Byte sector);
    static vector<Byte>                  MakeDataField      (DiskFieldKind kind, std::span<const Byte> bytes);
    static void                          WriteGuestNibble   (DiskImage & img, int track, size_t & bitPos, Byte nibble, int cells);
    static vector<Byte>                  ReadFromDrive      (Disk2NibbleEngine & drive, size_t cells);
    static vector<Byte>                  GetFieldBytes      (const DiskImage & img, int track, const LocatedField & field);

    //  Whether a field has a cell in the `count` cells from `first`.
    static bool                          IsFieldInStretch   (const LocatedField & field, size_t first, size_t count, size_t trackBits);

    //  The sectors with no cell in that stretch.
    static std::map<Byte, vector<Byte>>  GetSectorsOutside  (const std::map<Byte, vector<Byte>>  &  sectors,
                                                             const vector<LocatedField>          &  fields,
                                                             size_t                                 first,
                                                             size_t                                 count,
                                                             size_t                                 trackBits);

    //  Reads a turn at a quarter track in a drive, and returns the given sectors
    //  that are in it. The bytes to find are those in `before`.
    static std::map<Byte, vector<Byte>>  ReadSectorsInDrive (DiskImage                           &  img,
                                                             int                                    quarterTrack,
                                                             const DiskImage                     &  before,
                                                             int                                    track,
                                                             const vector<LocatedField>          &  fields,
                                                             const std::map<Byte, vector<Byte>>  &  expected);
};
