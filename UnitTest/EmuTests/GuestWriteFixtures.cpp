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
#include "Machines/Apple2/Common/WozLoader.h"
#include "FluxTestImages.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::MakeFluxAndHalfTrackWoz
//
//  Every byte of each track is `fill`.
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> GuestWriteFixtures::MakeFluxAndHalfTrackWoz (Byte fill)
{
    constexpr size_t           kTrackBits = 5120;
    constexpr int              kBitQts[]  = { kWozHalfQt - 2, kWozHalfQt, kWozHalfQt + 2 };
    const vector<Byte>         cells (kTrackBits / 8, fill);
    vector<WozSyntheticTrack>  tracks;
    vector<Byte>               woz;



    tracks.push_back ({ FluxTestImages::BitsToNominalFlux (cells, kTrackBits), 0, true, { kWozFluxQt } });

    for (int quarterTrack : kBitQts)
    {
        tracks.push_back ({ cells, kTrackBits, false, { quarterTrack } });
    }

    AssertSucceeded (WozLoader::BuildSyntheticV21 (tracks, woz));

    return woz;
}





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
//  GuestWriteFixtures::LatchRestOfSector
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::LatchRestOfSector (
    Disk2NibbleEngine      &  drive,
    const GuestWrite       &  write,
    std::span<const Byte>     bytes,
    size_t                    firstNibble)
{
    vector<Byte>  field = MakeDataField (write.kind, bytes);
    size_t        i     = 0;



    for (i = firstNibble; i < field.size(); i++)
    {
        LatchGuestNibble (drive, field[i], LatchFramer::kNibbleCells);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::StartWrite
//
//  Part of a write. The drive is in write mode afterward.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::StartWrite (Disk2NibbleEngine & drive, DiskImage & img, int quarterTrack)
{
    constexpr Byte      kNibble = 0xD5;
    constexpr uint32_t  kCycles = 400;



    drive.SetDiskImage    (&img);
    drive.SetCurrentTrack (quarterTrack);
    drive.SetMotorOn      (true);
    drive.SetWriteMode    (true);
    drive.WriteLatch      (kNibble);
    drive.Tick            (kCycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::AssertSameTracks
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::AssertSameTracks (const DiskImage & expected, const DiskImage & actual)
{
    int  slot = 0;



    Assert::AreEqual (expected.GetTrackCount(), actual.GetTrackCount());

    for (slot = 0; slot < expected.GetTrackCount(); slot++)
    {
        Assert::IsTrue (expected.GetTrackBits (slot) == actual.GetTrackBits (slot), std::format (L"the cells in slot {}", slot).c_str());
        Assert::IsTrue (expected.GetFluxTrack (slot).GetBytes() == actual.GetFluxTrack (slot).GetBytes(), std::format (L"the flux in slot {}", slot).c_str());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::GetWriteLength
//
//  The cells LatchGuestSector writes.
//
////////////////////////////////////////////////////////////////////////////////

size_t GuestWriteFixtures::GetWriteLength (const GuestWrite & write, std::span<const Byte> bytes)
{
    return (size_t) write.syncCount * write.syncCells + MakeDataField (write.kind, bytes).size() * NibbleImageCodec::kBitsPerNibble;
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





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::GetFieldBytes
//
//  A field's bytes. The field can start at any cell, and can cross the end of
//  the track.
//
////////////////////////////////////////////////////////////////////////////////

vector<Byte> GuestWriteFixtures::GetFieldBytes (const DiskImage & img, int track, const LocatedField & field)
{
    size_t        trackBits = img.GetTrackBitCount (track);
    size_t        length    = (field.endCell + trackBits - field.startCell) % trackBits / NibbleImageCodec::kBitsPerNibble;
    size_t        i         = 0;
    vector<Byte>  bytes (length, 0);



    for (i = 0; i < length * NibbleImageCodec::kBitsPerNibble; i++)
    {
        Byte &  value = bytes[i / NibbleImageCodec::kBitsPerNibble];

        value = static_cast<Byte> ((value << 1) | img.ReadBit (track, field.startCell + i));
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::IsFieldInStretch
//
////////////////////////////////////////////////////////////////////////////////

bool GuestWriteFixtures::IsFieldInStretch (const LocatedField & field, size_t first, size_t count, size_t trackBits)
{
    size_t  length = (field.endCell + trackBits - field.startCell) % trackBits;
    size_t  after  = (field.startCell + trackBits - first % trackBits) % trackBits;



    return after < count || after + length > trackBits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::GetSectorsOutside
//
////////////////////////////////////////////////////////////////////////////////

std::map<Byte, vector<Byte>> GuestWriteFixtures::GetSectorsOutside (
    const std::map<Byte, vector<Byte>>  &  sectors,
    const vector<LocatedField>          &  fields,
    size_t                                 first,
    size_t                                 count,
    size_t                                 trackBits)
{
    std::map<Byte, vector<Byte>>  outside = sectors;



    for (const LocatedField & address : fields)
    {
        if (address.role == FieldRole::Address && address.pairedField >= 0 &&
            (IsFieldInStretch (address, first, count, trackBits) || IsFieldInStretch (fields[address.pairedField], first, count, trackBits)))
        {
            outside.erase (address.sector);
        }
    }

    return outside;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::ReadSectorsInDrive
//
//  The drive reads for a little more than a turn, so a sector that crosses
//  the first cell read is read whole.
//
////////////////////////////////////////////////////////////////////////////////

std::map<Byte, vector<Byte>> GuestWriteFixtures::ReadSectorsInDrive (
    DiskImage                           &  img,
    int                                    quarterTrack,
    const DiskImage                     &  before,
    int                                    track,
    const vector<LocatedField>          &  fields,
    const std::map<Byte, vector<Byte>>  &  expected)
{
    static constexpr size_t  kPastTurnCells = 4000;



    Disk2NibbleEngine             drive;
    std::map<Byte, vector<Byte>>  sectors;
    vector<Byte>                  nibbles;



    InsertAt (drive, img, quarterTrack);

    nibbles = ReadFromDrive (drive, before.GetTrackBitCount (track) + kPastTurnCells);

    for (const auto & [sector, bytes] : expected)
    {
        const LocatedField &  address = FindAddress (fields, fields.front().kind, sector);

        if (HasSequence (nibbles, GetFieldBytes (before, track, address)) &&
            HasSequence (nibbles, GetFieldBytes (before, track, fields[address.pairedField])))
        {
            sectors[sector] = bytes;
        }
    }

    return sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::AssertLosesOnlyWhatIsErased
//
//  Reads the track at a quarter track in the drive, in the image and in the
//  reloaded file. Only the sectors with a cell in the erased stretch may be
//  lost. `before` has the track as it was before the erase. Returns the number
//  of sectors outside the stretch.
//
////////////////////////////////////////////////////////////////////////////////

size_t GuestWriteFixtures::AssertLosesOnlyWhatIsErased (
    const DiskImage     &  before,
    DiskImage           &  mounted,
    const DiskImage     *  reloaded,
    int                    quarterTrack,
    size_t                 first,
    size_t                 count,
    const std::wstring  &  label)
{
    int                           beforeSlot = before.ResolveQuarterTrack (quarterTrack);
    int                           slot       = mounted.ResolveQuarterTrack (quarterTrack);
    vector<LocatedField>          fields     = LocateFields (before, beforeSlot);
    std::map<Byte, vector<Byte>>  expected   = GetSectorsOutside (ReadTrackSectors (before, beforeSlot), fields, first, count, before.GetTrackBitCount (beforeSlot));
    std::map<Byte, vector<Byte>>  inDrive;
    std::map<Byte, vector<Byte>>  onDisk;
    std::map<Byte, vector<Byte>>  inFile;



    Assert::AreEqual (before.GetTrackBitCount (beforeSlot), mounted.GetTrackBitCount (slot), L"the track must be the same length after the write");
    Assert::IsFalse  (expected.empty(), L"there must be sectors to look for");

    inDrive = ReadSectorsInDrive (mounted, quarterTrack, before, beforeSlot, fields, expected);
    onDisk  = ReadTrackSectors   (mounted, slot);
    inFile  = (reloaded != nullptr) ? ReadTrackSectors (*reloaded, reloaded->ResolveQuarterTrack (quarterTrack)) : expected;

    Assert::IsTrue (inDrive == expected && onDisk == expected && inFile == expected,
        std::format (L"{}, quarter track {}: {} of {} sectors read in the drive, {} on the track, {} after a save",
                     label, quarterTrack, inDrive.size(), expected.size(), onDisk.size(), inFile.size()).c_str());

    return expected.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::CheckTracksBesideHalfTrack
//
//  Writes a sector's data field half a track past the drive track, and reads
//  the whole tracks on either side, in the drive and after a save. The write
//  erases the same stretch from each of them, and only the sectors with a
//  cell in that stretch may be lost.
//
//  Each write ends at a different distance from an address field on the whole
//  tracks: in the gap before it, in the address field, and in its data field.
//  None ends in the last sync bytes of the gap. No sync is left there for the
//  drive to read the address field by, and a real drive loses it as well.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::CheckTracksBesideHalfTrack (
    const TrackCodec    &  codec,
    const vector<Byte>  &  file,
    const GuestWrite    &  write,
    size_t                 sectorsPerTrack,
    int                    slotsPerTrack)
{
    static constexpr int   kEndsFromAddress[] = { -61, -42, -20, 30, 1003 };
    static constexpr int   kReach             = DiskImage::kQuarterTracksPerWholeTrack / 2;
    static constexpr int   kSides             = 2;
    DiskImage              before;
    vector<LocatedField>   fields;
    vector<Byte>           sector (DiskFieldFormat::kSectorBytes, 0x3C);
    vector<Byte>           saved;
    size_t                 length             = GetWriteLength (write, sector);
    size_t                 trackBits          = 0;
    size_t                 address            = 0;
    size_t                 start              = 0;
    size_t                 outside            = 0;
    int                    slots[kSides]      = { kDriveTrack * slotsPerTrack, (kDriveTrack + 1) * slotsPerTrack };
    int                    quarters[kSides]   = { kHalfTrack - kReach, kHalfTrack + kReach };
    int                    side               = 0;



    AssertSucceeded (codec.load (file, before));

    for (side = 0; side < kSides; side++)
    {
        Assert::AreEqual (before.GetTrackBitCount (slots[0]), before.GetTrackBitCount (slots[side]), L"the tracks must be the same length");
        Assert::AreEqual (sectorsPerTrack, ReadTrackSectors (before, slots[side]).size(), L"every sector must read before the write");
    }

    fields    = LocateFields (before, slots[0]);
    trackBits = before.GetTrackBitCount (slots[0]);
    address   = fields[(size_t) FindAddress (fields, write.kind, kDriveSector).pairedField + 1].startCell;

    for (int fromAddress : kEndsFromAddress)
    {
        DiskImage          mounted;
        DiskImage          reloaded;
        Disk2NibbleEngine  drive;

        AssertSucceeded (codec.load (file, mounted));

        start = (address + trackBits + fromAddress - length) % trackBits;

        InsertAt (drive, mounted, kHalfTrack);
        LatchGuestSector      (drive, start, write, sector);

        Assert::AreEqual ((start + length) % trackBits, drive.GetBitPosition(), L"the cell the write ends at");
        drive.SetWriteMode (false);

        AssertSucceeded (codec.serialize (mounted, file, saved));
        AssertSucceeded (codec.load (saved, reloaded));
        AssertEveryByteIsANibble (reloaded);

        for (side = 0; side < kSides; side++)
        {
            Assert::AreEqual (slots[side], mounted.ResolveQuarterTrack (quarters[side]), L"the slot of the whole track");

            outside = AssertLosesOnlyWhatIsErased (before, mounted, &reloaded, quarters[side], start, length,
                                                   std::format (L"write end {} cells from the address field", fromAddress));

            Assert::AreEqual (sectorsPerTrack - (fromAddress > 0 ? 2 : 1), outside, L"the write must erase part of one sector, or of two");
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::CheckHalfTrackBesideWholeTrack
//
//  Writes a sector's data field half a track past the drive track, and then
//  one on the whole track to either side of it. The second write erases the
//  same stretch from the half track, and only the half track's sectors with a
//  cell in that stretch may be lost. The whole track on the other side loses
//  only what the first write erased.
//
//  The second write ends near the address field after the sector written at
//  the half track, or near one far from it, and then that sector must read.
//
//  The half track is checked after a save only when the file has half tracks.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::CheckHalfTrackBesideWholeTrack (
    const TrackCodec    &  codec,
    const vector<Byte>  &  file,
    const GuestWrite    &  write,
    int                    slotsPerTrack)
{
    static constexpr int     kEndsFromAddress[] = { -20, 30 };
    static constexpr Byte    kFarSector         = 7;
    static constexpr Byte    kNearSectors[]     = { kDriveSector, kFarSector };
    static constexpr int     kReach             = DiskImage::kQuarterTracksPerWholeTrack / 2;
    static constexpr int     kSides[]           = { -kReach, kReach };
    static constexpr size_t  kStartOffset       = 3;
    bool                     hasHalfTracks      = slotsPerTrack > 1;
    DiskImage                before;
    DiskImage                between;
    vector<LocatedField>     fields;
    vector<Byte>             halfSector  (DiskFieldFormat::kSectorBytes, 0x3C);
    vector<Byte>             wholeSector (DiskFieldFormat::kSectorBytes, 0xA5);
    vector<Byte>             saved;
    size_t                   length             = GetWriteLength (write, halfSector);
    size_t                   trackBits          = 0;
    size_t                   halfStart          = 0;
    size_t                   address            = 0;
    size_t                   start              = 0;



    AssertSucceeded (codec.load (file, before));

    fields    = LocateFields  (before, kDriveTrack * slotsPerTrack);
    halfStart = GetWriteStart (before, kDriveTrack * slotsPerTrack, fields, write.kind, kDriveSector) + kStartOffset;
    trackBits = before.GetTrackBitCount (kDriveTrack * slotsPerTrack);

    AssertSucceeded (codec.load (file, between));
    WriteAtQuarterTrack (between, kHalfTrack, halfStart, write, halfSector);

    Assert::IsTrue (ReadTrackSectors (between, between.ResolveQuarterTrack (kHalfTrack))[kDriveSector] == halfSector, L"the half track must have the sector written to it");

    for (int side : kSides)
    {
        for (Byte nearSector : kNearSectors)
        {
            address = fields[(size_t) FindAddress (fields, write.kind, nearSector).pairedField + 1].startCell;

            for (int fromAddress : kEndsFromAddress)
            {
                DiskImage     mounted;
                DiskImage     reloaded;
                std::wstring  label = std::format (L"write at quarter track {} that ends {} cells from the address field after sector {}", kHalfTrack + side, fromAddress, nearSector);

                AssertSucceeded (codec.load (file, mounted));

                start = (address + trackBits + fromAddress - length) % trackBits;

                WriteAtQuarterTrack (mounted, kHalfTrack,        halfStart, write, halfSector);
                WriteAtQuarterTrack (mounted, kHalfTrack + side, start,     write, wholeSector);

                AssertSucceeded (codec.serialize (mounted, file, saved));
                AssertSucceeded (codec.load (saved, reloaded));
                AssertEveryByteIsANibble (reloaded);

                (void) AssertLosesOnlyWhatIsErased (between, mounted, hasHalfTracks ? &reloaded : nullptr, kHalfTrack, start, length, label);
                (void) AssertLosesOnlyWhatIsErased (before, mounted, &reloaded, kHalfTrack - side, halfStart, length, label);

                Assert::AreEqual (nearSector == kFarSector, ReadTrackSectors (mounted, mounted.ResolveQuarterTrack (kHalfTrack))[kDriveSector] == halfSector,
                    std::format (L"{}: whether the sector written at the half track reads", label).c_str());
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GuestWriteFixtures::WriteAtQuarterTrack
//
//  One write in a drive with the head at a quarter track, from a cell of the
//  track to the end of a sector's data field.
//
////////////////////////////////////////////////////////////////////////////////

void GuestWriteFixtures::WriteAtQuarterTrack (
    DiskImage              &  img,
    int                       quarterTrack,
    size_t                    startCell,
    const GuestWrite       &  write,
    std::span<const Byte>     bytes)
{
    Disk2NibbleEngine  drive;



    InsertAt (drive, img, quarterTrack);
    LatchGuestSector      (drive, startCell, write, bytes);
    drive.SetWriteMode    (false);
}
