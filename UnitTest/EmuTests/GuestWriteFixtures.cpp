#include "Pch.h"

#include "GuestWriteFixtures.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/LatchFramer.h"
#include "Devices/Disk/Inspector/TrackCopy.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/TrackBitReader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::MakeThirteenSectorBytes
//
//  A varied 13-sector disk. No two sectors of a track are the same, so a
//  missing or misplaced sector changes the comparison.
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> GuestWriteFixtures::MakeThirteenSectorBytes()
{
    vector<Byte>  sectors (ThirteenSectorCodec::kImageByteSize, 0);
    size_t        i = 0;



    for (i = 0; i < sectors.size(); i++)
    {
        sectors[i] = static_cast<Byte> ((i * 7 + (i / ThirteenSectorCodec::kSectorByteSize)) & 0xFF);
    }

    return sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::GetFirstDifference
//
//  The offset of the first byte that differs, or the size of the buffer
//  when every byte matches.
//
////////////////////////////////////////////////////////////////////////////////

size_t GuestWriteFixtures::GetFirstDifference (const vector<Byte> & expected, const vector<Byte> & actual)
{
    Assert::AreEqual (expected.size(), actual.size(), L"the two buffers must be the same size");

    return static_cast<size_t> (std::ranges::mismatch (expected, actual).in1 - expected.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::LocateFields
//
////////////////////////////////////////////////////////////////////////////////

vector<LocatedField> GuestWriteFixtures::LocateFields (const DiskImage & img, int track)
{
    FramedTrack           framed;
    vector<LocatedField>  fields;



    LatchFramer::Frame   (*TrackCopy::MakeFromImage (img, track), framed);
    FieldLocator::Locate (framed, FieldMarks::MakeStandard(), fields);

    return fields;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::MakeSixteenSectorBytes
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> GuestWriteFixtures::MakeSixteenSectorBytes()
{
    vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0);
    size_t        i = 0;



    for (i = 0; i < sectors.size(); i++)
    {
        sectors[i] = static_cast<Byte> ((i * 7 + (i / NibbleFormat::kSectorByteSize)) & 0xFF);
    }

    return sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::AssertSixteenSectorDiskReads
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::AssertSixteenSectorDiskReads (const DiskImage & img, const vector<Byte> & expected)
{
    vector<Byte>        recovered;
    SectorDecodeReport  report;
    int                 track = 0;



    AssertSucceeded (Denibblizer::Denibblize (img, DiskFormat::Dsk, recovered, report));

    Assert::AreEqual (NibbleFormat::kTrackCount, report.GetTrackCount(),
        L"every track must have been examined");

    for (track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        Assert::AreEqual ((int) SectorDecodeReport::kFullCoverage, (int) report.GetCoverage (track),
            std::format (L"every sector of track {} must be on it", track).c_str());
    }

    Assert::AreEqual (expected.size(), GetFirstDifference (expected, recovered),
        L"every sector must read back; the actual value is the offset of the first wrong byte");
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::AssertThirteenSectorDiskReads
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::AssertThirteenSectorDiskReads (const DiskImage & img, const vector<Byte> & expected)
{
    vector<Byte>        recovered;
    SectorDecodeReport  report;
    int                 track = 0;



    ThirteenSectorCodec::Denibblize (img, recovered, report);

    Assert::AreEqual (ThirteenSectorCodec::kTrackCount, report.GetTrackCount(),
        L"every track must have been examined");

    for (track = 0; track < ThirteenSectorCodec::kTrackCount; track++)
    {
        Assert::IsTrue (report.GetOutcome (track) == TrackDecodeOutcome::Complete,
            L"every track must have all thirteen address fields");
        Assert::AreEqual ((int) SectorDecodeReport::kFullCoverage, (int) report.GetCoverage (track));
    }

    Assert::AreEqual (expected.size(), GetFirstDifference (expected, recovered),
        L"every sector must read back; the actual value is the offset of the first wrong byte");
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::WriteGuestNibble
//
//  One nibble through the guest's write path, most significant bit first,
//  then zero cells up to the width of the nibble.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::WriteGuestNibble (DiskImage & img, int track, size_t & bitPos, Byte nibble, int cells)
{
    size_t  trackBits = img.GetTrackBitCount (track);
    int     cell      = 0;
    Byte    bit       = 0;



    for (cell = 0; cell < cells; cell++)
    {
        bit = (cell < LatchFramer::kNibbleCells) ? static_cast<Byte> ((nibble >> (LatchFramer::kNibbleCells - 1 - cell)) & 1)
                                                 : static_cast<Byte> (0);

        img.WriteBit (track, bitPos, bit);
        bitPos = (bitPos + 1) % trackBits;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::FindAddress
//
////////////////////////////////////////////////////////////////////////////////

const LocatedField & GuestWriteFixtures::FindAddress (const vector<LocatedField> & fields, DiskFieldKind kind, Byte sector)
{
    auto  address = std::ranges::find_if (fields, [kind, sector] (const LocatedField & f)
    {
        return f.role == FieldRole::Address && f.kind == kind && f.sector == sector;
    });



    Assert::IsTrue (address != fields.end(), L"the sector's address field must be on the track");

    return *address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::MakeDataField
//
//  A data field's nibbles as DOS writes them, from the prologue to the $EB after
//  the epilogue.
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> GuestWriteFixtures::MakeDataField (DiskFieldKind kind, std::span<const Byte> bytes)
{
    vector<Byte>     body;
    vector<Byte>     nibbles;
    DiskMarkPattern  prologue = DiskFieldFormat::GetDataPrologue();
    DiskMarkPattern  epilogue = DiskFieldFormat::GetEpilogue();
    Byte             checksum = 0;
    int              i        = 0;



    DiskFieldFormat::EncodeData (kind, bytes, body, checksum);

    for (i = 0; i < prologue.GetLength(); i++)
    {
        nibbles.push_back (prologue.GetValue (i));
    }

    nibbles.insert (nibbles.end(), body.begin(), body.end());
    nibbles.push_back (checksum);

    for (i = 0; i < epilogue.GetLength(); i++)
    {
        nibbles.push_back (epilogue.GetValue (i));
    }

    nibbles.push_back (DiskFieldFormat::kEpilogueTail);

    return nibbles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::GetWriteStart
//
//  The cell a DOS write to a sector starts at, a fixed distance after the
//  sector's address field.
//
////////////////////////////////////////////////////////////////////////////////

size_t GuestWriteFixtures::GetWriteStart (
    const DiskImage             &  img,
    int                            track,
    const vector<LocatedField>  &  fields,
    DiskFieldKind                  kind,
    Byte                           sector)
{
    static constexpr int  kLeadInNibbles = 3;



    return (FindAddress (fields, kind, sector).endCell + kLeadInNibbles * NibbleImageCodec::kBitsPerNibble) % img.GetTrackBitCount (track);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::WriteGuestSector
//
//  Rewrites one sector's data field over the old one, as a DOS write does:
//  a run of wide sync, then the data field.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::WriteGuestSector (
    DiskImage                   &  img,
    int                            track,
    const vector<LocatedField>  &  fields,
    const GuestWrite            &  write,
    Byte                           sector,
    std::span<const Byte>          bytes)
{
    size_t  bitPos = GetWriteStart (img, track, fields, write.kind, sector);
    int     i      = 0;



    for (i = 0; i < write.syncCount; i++)
    {
        WriteGuestNibble (img, track, bitPos, NibbleImageCodec::kSyncNibble, write.syncCells);
    }

    for (Byte nibble : MakeDataField (write.kind, bytes))
    {
        WriteGuestNibble (img, track, bitPos, nibble, LatchFramer::kNibbleCells);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::GetGapAfterSector
//
//  The cells from the end of a sector's data field to the start of the
//  next field.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t GuestWriteFixtures::GetGapAfterSector (
    const vector<LocatedField>  &  fields,
    uint32_t                       cellCount,
    DiskFieldKind                  kind,
    Byte                           sector)
{
    int  data = FindAddress (fields, kind, sector).pairedField;



    Assert::IsTrue (data >= 0, L"the sector's data field must be on the track");

    return (fields[(data + 1) % fields.size()].startCell + cellCount - fields[data].endCell) % cellCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::RewriteSectorOnEveryMount
//
//  Each cycle is one mount: a guest rewrites one sector, the disk is saved,
//  and the saved file is loaded again. The gap after the sector must not get
//  shorter from save to save. If it does, enough saves destroy the next
//  address field. A write ends partway through a sync byte, so the rest of
//  that byte can change the gap by a byte or two. The gap can get longer,
//  because a save takes any surplus from the longest gap of the track.
//  `file` and the sector's bytes in `sectorBytes` are updated.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::RewriteSectorOnEveryMount (
    const TrackCodec  &  codec,
    vector<Byte>      &  file,
    std::span<Byte>      sectorBytes,
    int                  track,
    const GuestWrite  &  write,
    Byte                 sector,
    int                  cycles)
{
    static constexpr int  kMostChange = 2 * LatchFramer::kNibbleCells;
    vector<Byte>          saved;
    vector<LocatedField>  fields;
    uint32_t              firstGap    = 0;
    uint32_t              gap         = 0;
    int                   cycle       = 0;



    for (cycle = 0; cycle <= cycles; cycle++)
    {
        DiskImage  mounted;

        AssertSucceeded (codec.load (file, mounted));

        fields   = LocateFields (mounted, track);
        gap      = GetGapAfterSector (fields, (uint32_t) mounted.GetTrackBitCount (track), write.kind, sector);
        firstGap = (cycle == 0) ? gap : ((cycle == 1) ? std::min (gap, firstGap) : firstGap);

        Assert::IsTrue (gap + kMostChange >= firstGap, std::format (L"the gap after the field is {} cells after save {}, and {} at first", gap, cycle, firstGap).c_str());

        if (cycle < cycles)
        {
            std::ranges::fill (sectorBytes, (Byte) (cycle * 5 + 1));
            WriteGuestSector (mounted, track, fields, write, sector, sectorBytes);

            AssertSucceeded (codec.serialize (mounted, file, saved));
            file = saved;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::InsertAt
//
//  A drive adds a half track only to a loaded disk, and a codec's Load does
//  not mark its image as loaded.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::InsertAt (Disk2NibbleEngine & drive, DiskImage & img, int quarterTrack)
{
    if (!img.IsLoaded())
    {
        img.SetLoadedForTest (true, img.IsDirty());
    }

    drive.SetDiskImage    (&img);
    drive.SetMotorOn      (true);
    drive.SetCurrentTrack (quarterTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::InsertInDrive
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::InsertInDrive (Disk2NibbleEngine & drive, DiskImage & img, int track)
{
    InsertAt (drive, img, track * DiskImage::kQuarterTracksPerWholeTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::LatchGuestNibble
//
//  One nibble from the write latch, as a DOS write loop times it.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::LatchGuestNibble (Disk2NibbleEngine & drive, Byte nibble, int cells)
{
    drive.SetShiftLoadMode (true);
    drive.WriteLatch       (nibble);
    drive.Tick             (Disk2NibbleEngine::kCyclesPerBit);
    drive.SetShiftLoadMode (false);
    drive.Tick             (static_cast<uint32_t> (Disk2NibbleEngine::kCyclesPerBit * (cells - 1)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::LatchGuestSector
//
//  Turns the disk to a cell and writes a sector's data field from there, or
//  the first `nibbleCount` nibbles of it. The drive is in write mode afterward.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::LatchGuestSector (
    Disk2NibbleEngine      &  drive,
    size_t                    startCell,
    const GuestWrite       &  write,
    std::span<const Byte>     bytes,
    size_t                    nibbleCount)
{
    vector<Byte>  field = MakeDataField (write.kind, bytes);
    int           i     = 0;



    field.resize (std::min (field.size(), nibbleCount));

    while (drive.GetBitPosition() != startCell)
    {
        drive.Tick (Disk2NibbleEngine::kCyclesPerBit);
    }

    drive.SetWriteMode (true);

    for (i = 0; i < write.syncCount; i++)
    {
        LatchGuestNibble (drive, NibbleImageCodec::kSyncNibble, write.syncCells);
    }

    for (Byte nibble : field)
    {
        LatchGuestNibble (drive, nibble, LatchFramer::kNibbleCells);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::ReadFromDrive
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> GuestWriteFixtures::ReadFromDrive (Disk2NibbleEngine & drive, size_t cells)
{
    vector<Byte>  nibbles;
    Byte          nibble = 0;
    size_t        cell   = 0;



    for (cell = 0; cell < cells; cell++)
    {
        drive.Tick (Disk2NibbleEngine::kCyclesPerBit);

        if (drive.ConsumeFreshNibble (nibble))
        {
            nibbles.push_back (nibble);
        }
    }

    return nibbles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::HasSequence
//
////////////////////////////////////////////////////////////////////////////////

bool GuestWriteFixtures::HasSequence (const vector<Byte> & nibbles, std::span<const Byte> sequence)
{
    Assert::IsFalse (sequence.empty(), L"there must be a sequence to look for");

    return !std::ranges::search (nibbles, sequence).empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::ReadTrackSectors
//
//  The bytes of every sector of a track whose address and data fields read.
//
////////////////////////////////////////////////////////////////////////////////

std::map<Byte, vector<Byte>> GuestWriteFixtures::ReadTrackSectors (const DiskImage & img, int track)
{
    std::map<Byte, vector<Byte>>  sectors;
    vector<LocatedField>          fields = LocateFields (img, track);



    for (const LocatedField & address : fields)
    {
        if (address.role == FieldRole::Address && address.isAddressChecksumGood && address.isEpilogueStandard && address.pairedField >= 0)
        {
            const LocatedField &  data = fields[address.pairedField];

            if (data.data.isChecksumGood && data.isEpilogueStandard)
            {
                sectors[address.sector].assign (data.GetSectorBytes().begin(), data.GetSectorBytes().end());
            }
        }
    }

    return sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::GetNextSectorBytes
//
//  A track's nibbles from the address field after a sector to the end of its
//  data field.
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> GuestWriteFixtures::GetNextSectorBytes (
    const DiskImage             &  img,
    int                            track,
    const vector<LocatedField>  &  fields,
    DiskFieldKind                  kind,
    Byte                           sector)
{
    size_t                next    = (size_t) FindAddress (fields, kind, sector).pairedField + 1;
    const LocatedField &  address = fields[next];
    const LocatedField &  data    = fields[next + 1];
    size_t                bitPos  = address.startCell;
    vector<Byte>          nibbles;



    Assert::IsTrue (address.role == FieldRole::Address && data.role == FieldRole::Data && address.startCell < data.endCell, L"the next sector must be whole");

    while (bitPos < data.endCell)
    {
        nibbles.push_back (TrackBitReader::ReadNibbleAt (img, track, bitPos));
    }

    return nibbles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::AssertEveryByteIsANibble
//
//  Every byte of every track of a newly loaded file has its high bit set. A
//  codec can add two zero cells after a sync byte, so any other zero cell
//  where a nibble should start is from a byte that isn't one.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::AssertEveryByteIsANibble (const DiskImage & img)
{
    static constexpr Byte    kHighBit   = 0x80;
    static constexpr Byte    kZeroMask  = 0xC0;
    static constexpr size_t  kZeroCells = 2;
    const Byte *             bits       = nullptr;
    size_t                   trackBits  = 0;
    size_t                   cell       = 0;
    size_t                   at         = 0;
    size_t                   shift      = 0;
    int                      track      = 0;
    Byte                     value      = 0;
    Byte                     nibble     = 0;



    Assert::IsTrue (img.GetTrackCount() > 0, L"there must be tracks to check");

    for (track = 0; track < img.GetTrackCount(); track++)
    {
        bits      = img.GetTrackBits     (track).data();
        trackBits = img.GetTrackBitCount (track);
        nibble    = 0;
        cell      = 0;

        while (cell + NibbleImageCodec::kBitsPerNibble <= trackBits)
        {
            at    = cell / NibbleImageCodec::kBitsPerNibble;
            shift = cell % NibbleImageCodec::kBitsPerNibble;

            value = static_cast<Byte> (bits[at] << shift);

            if (shift != 0)
            {
                value = static_cast<Byte> (value | (bits[at + 1] >> (NibbleImageCodec::kBitsPerNibble - shift)));
            }

            if (nibble == NibbleImageCodec::kSyncNibble && (value & kZeroMask) == 0)
            {
                nibble  = 0;
                cell   += kZeroCells;
                continue;
            }

            nibble  = value;
            cell   += NibbleImageCodec::kBitsPerNibble;

            if ((nibble & kHighBit) == 0)
            {
                Assert::Fail (std::format (L"the nibble before cell {} of track {} is ${:02X}", cell, track, nibble).c_str());
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::CheckNextSectorAfterGuestWrite
//
//  Writes one sector through the drive at each of the 8 cell offsets, and
//  reads on from the end of the write. The disk is mounted again for each
//  offset, or once for all of them. The slot written is the one of a whole
//  track. An image with half tracks has two slots for each whole track.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::CheckNextSectorAfterGuestWrite (
    const TrackCodec    &  codec,
    const vector<Byte>  &  file,
    const GuestWrite    &  write,
    size_t                 sectorsPerTrack,
    bool                   isOneMount,
    int                    slotsPerTrack)
{
    static constexpr size_t             kGapCells = 400;
    std::unique_ptr<DiskImage>          mounted;
    std::map<Byte, vector<Byte>>        expected;
    std::map<Byte, vector<Byte>>        onDisk;
    vector<LocatedField>                fields;
    vector<Byte>                        saved;
    vector<Byte>                        nibbles;
    vector<Byte>                        next;
    size_t                              start     = 0;
    size_t                              offset    = 0;
    int                                 slot      = kDriveTrack * slotsPerTrack;



    for (offset = 0; offset < NibbleImageCodec::kBitsPerNibble; offset++)
    {
        Disk2NibbleEngine  drive;
        DiskImage          reloaded;

        if (mounted == nullptr || !isOneMount)
        {
            mounted = std::make_unique<DiskImage>();
            AssertSucceeded (codec.load (file, *mounted));

            fields   = LocateFields (*mounted, slot);
            next     = GetNextSectorBytes (*mounted, slot, fields, write.kind, kDriveSector);
            start    = GetWriteStart (*mounted, slot, fields, write.kind, kDriveSector);
            expected = ReadTrackSectors (*mounted, slot);
            Assert::AreEqual (sectorsPerTrack, expected.size(), L"every sector must read before the write");
        }

        std::ranges::fill (expected[kDriveSector], (Byte) (offset * 5 + 1));

        InsertInDrive    (drive, *mounted, kDriveTrack);
        LatchGuestSector (drive, start + offset, write, expected[kDriveSector]);
        drive.SetWriteMode (false);

        nibbles = ReadFromDrive (drive, next.size() * NibbleImageCodec::kBitsPerNibble + kGapCells);
        onDisk  = ReadTrackSectors (*mounted, slot);

        Assert::IsTrue (HasSequence (nibbles, next), std::format (L"offset {}: the drive must read the next sector after the write", offset).c_str());
        Assert::IsTrue (onDisk == expected, std::format (L"offset {}: {} of the track's {} sectors read before a save", offset, onDisk.size(), sectorsPerTrack).c_str());

        AssertSucceeded (codec.serialize (*mounted, file, saved));
        AssertSucceeded (codec.load (saved, reloaded));
        AssertEveryByteIsANibble (reloaded);

        Assert::IsTrue (ReadTrackSectors (reloaded, slot) == expected, std::format (L"offset {}: every sector must read after a save", offset).c_str());
    }
}
