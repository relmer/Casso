#include "Pch.h"

#include "GuestWriteFixtures.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HalfTrackSaveTests
//
//  A guest write between two whole tracks, saved by the disk store. A .dsk, a
//  .nib and a 40-track .app have no place for it, so the save goes to a
//  recovered .woz and the file isn't written. Everything is in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HalfTrackSaveTests)
{
public:

    using Fixtures = GuestWriteFixtures;
    using Files    = std::map<string, vector<Byte>>;

    static constexpr int   kSlot       = 6;
    static constexpr int   kDrive      = 0;
    static constexpr int   kReach      = DiskImage::kQuarterTracksPerWholeTrack / 2;
    static constexpr Byte  kHalfFill   = 0x3C;
    static constexpr int   kSectors    = 16;

    //  The first quarter track past the last track of a 35-track file.
    static constexpr int     kTrack35        = DiskImage::kDefaultTrackCount * DiskImage::kQuarterTracksPerWholeTrack;

    //  A write at track 35 changes what a quarter track of track 34 reads, and
    //  one at track 36 changes nothing on the file's tracks.
    static constexpr int     kTrack36        = kTrack35 + DiskImage::kQuarterTracksPerWholeTrack;
    static constexpr size_t  kCellsAtTrack36 = 1000;



    static vector<Byte>  MakeFile (HRESULT (* serialize) (const DiskImage &, const vector<Byte> &, vector<Byte> &))
    {
        DiskImage     built;
        vector<Byte>  file;

        AssertSucceeded (Nibblizer::NibblizeDsk (Fixtures::MakeSixteenSectorBytes(), built));
        AssertSucceeded (serialize (built, vector<Byte>(), file));

        return file;
    }



    //  Each half track is a copy of the whole track before it.
    static vector<Byte>  MakeEightyTrackApp()
    {
        static constexpr size_t  kBlock = TrackstarImageCodec::kTrackBlockSize;

        vector<Byte>  forty  = MakeFile (TrackstarImageCodec::Serialize);
        vector<Byte>  eighty;
        int           track  = 0;

        for (track = 0; track < TrackstarImageCodec::kEightyTracks; track++)
        {
            auto  block = forty.begin() + static_cast<ptrdiff_t> (track / 2) * kBlock;

            eighty.insert (eighty.end(), block, block + kBlock);
            eighty[static_cast<size_t> (track) * kBlock + TrackstarImageCodec::kTrackFlagOffset] = TrackstarImageCodec::kEightyTrackFlag;
        }

        return eighty;
    }



    static void  Mount (DiskImageStore & store, const string & path, DiskFormat format, const vector<Byte> & file, Files & outFiles)
    {
        store.SetFlushSink ([&outFiles] (const string & written, const vector<Byte> & bytes)
        {
            outFiles[written] = bytes;
            return S_OK;
        });

        AssertSucceeded (store.MountFromBytes (kSlot, kDrive, path, format, file));
    }



    static void  WriteHalfTrack (DiskImage & image)
    {
        vector<Byte>          sector (DiskFieldFormat::kSectorBytes, kHalfFill);
        int                   slot   = image.ResolveWholeTrack (Fixtures::kDriveTrack);
        vector<LocatedField>  fields = Fixtures::LocateFields (image, slot);
        size_t                start  = Fixtures::GetWriteStart (image, slot, fields, Fixtures::kDos33Write.kind, Fixtures::kDriveSector);

        Fixtures::WriteAtQuarterTrack (image, Fixtures::kHalfTrack, start, Fixtures::kDos33Write, sector);
    }



    static std::map<Byte, vector<Byte>>  ReadAt (const DiskImage & image, int quarterTrack)
    {
        return Fixtures::ReadTrackSectors (image, image.ResolveQuarterTrack (quarterTrack));
    }



    static void  CheckSaveGoesToAWoz (const string & path, DiskFormat format, const vector<Byte> & file)
    {
        DiskImageStore                store;
        Files                         files;
        DiskImage                   * mounted   = nullptr;
        DiskImage                     recovered;
        string                        wozPath   = path.substr (0, path.rfind ('.')) + ".recovered.woz";
        HRESULT                       hr        = S_OK;
        std::map<Byte, vector<Byte>>  half;

        Mount (store, path, format, file, files);

        mounted = store.GetImage (kSlot, kDrive);
        WriteHalfTrack (*mounted);

        half = ReadAt (*mounted, Fixtures::kHalfTrack);
        Assert::IsTrue (half[Fixtures::kDriveSector] == vector<Byte> (DiskFieldFormat::kSectorBytes, kHalfFill), L"the half track must have the sector written to it");

        hr = store.GetFlusher().Flush (kSlot, kDrive);

        if (files.contains (path))
        {
            DiskImage  saved;

            saved.LoadFromBytes (format, files[path], path);

            Assert::Fail (std::format (L"the file was written: in memory track 17 has {} sectors, 17.5 has {} and 18 has {}; in the file 17 has {}, 17.5 has {} ({} the write) and 18 has {}",
                                       ReadAt (*mounted, Fixtures::kHalfTrack - kReach).size(), half.size(), ReadAt (*mounted, Fixtures::kHalfTrack + kReach).size(),
                                       ReadAt (saved, Fixtures::kHalfTrack - kReach).size(), ReadAt (saved, Fixtures::kHalfTrack).size(),
                                       ReadAt (saved, Fixtures::kHalfTrack) == half ? L"with" : L"without",
                                       ReadAt (saved, Fixtures::kHalfTrack + kReach).size()).c_str());
        }

        Assert::IsTrue   (FAILED (hr), L"a save that omits the half track must fail");
        Assert::IsTrue   (mounted->IsDirty(), L"the disk in the drive must have unsaved changes");
        Assert::AreEqual ((size_t) 1, files.size(), L"one recovered copy");
        Assert::IsTrue   (files.contains (wozPath), L"the recovered copy is beside the file");

        AssertSucceeded (WozLoader::Load (files[wozPath], recovered));

        for (int quarterTrack = Fixtures::kHalfTrack - kReach; quarterTrack <= Fixtures::kHalfTrack + kReach; quarterTrack += kReach)
        {
            std::map<Byte, vector<Byte>>  expected = ReadAt (*mounted, quarterTrack);

            Assert::IsFalse (expected.empty(), L"there must be sectors to look for");
            Assert::IsTrue  (ReadAt (recovered, quarterTrack) == expected, std::format (L"quarter track {} of the recovered copy", quarterTrack).c_str());
        }
    }



    //  Cells of 1 and 0 at a quarter track.
    static void  WriteCells (DiskImage & image, int quarterTrack, size_t start, size_t count)
    {
        Disk2NibbleEngine  drive;
        size_t             i = 0;

        drive.SetDiskImage    (&image);
        drive.SetMotorOn      (true);
        drive.SetCurrentTrack (quarterTrack);

        while (drive.GetBitPosition() != start)
        {
            (void) drive.StepCell (false, 0);
        }

        drive.SetWriteMode (true);

        for (i = 0; i < count; i++)
        {
            (void) drive.StepCell (true, i % 2 == 0 ? 1 : 0);
        }

        drive.SetWriteMode (false);
    }



    //  A track's buffer can be longer than the track, so this has only the
    //  track's cells, one to a byte.
    static vector<Byte>  GetCells (const DiskImage & image, int quarterTrack)
    {
        int           slot = image.ResolveQuarterTrack (quarterTrack);
        size_t        i    = 0;
        vector<Byte>  cells (image.GetTrackBitCount (slot), 0);

        for (i = 0; i < cells.size(); i++)
        {
            cells[i] = image.ReadBit (slot, i);
        }

        return cells;
    }



    //  For a write that doesn't damage a sector of a whole track.
    static void  CheckCellsGoToAWoz (const string & path, DiskFormat format, const vector<Byte> & file, int quarterTrack, size_t start, size_t count)
    {
        DiskImageStore  store;
        Files           files;
        DiskImage     * mounted = nullptr;
        DiskImage       recovered;
        string          wozPath = path.substr (0, path.rfind ('.')) + ".recovered.woz";
        HRESULT         hr      = S_OK;
        vector<Byte>    cells;

        Mount (store, path, format, file, files);

        mounted = store.GetImage (kSlot, kDrive);
        WriteCells (*mounted, quarterTrack, start, count);

        cells = GetCells (*mounted, quarterTrack);
        Assert::IsTrue (std::ranges::any_of (cells, [] (Byte value) { return value != 0; }), L"the write must be on the disk");

        hr = store.GetFlusher().Flush (kSlot, kDrive);

        Assert::IsFalse  (files.contains (path), L"the file was written without the cells written to the disk");
        Assert::IsTrue   (FAILED (hr), L"a save that omits a write must fail");
        Assert::IsTrue   (mounted->IsDirty(), L"the disk in the drive must have unsaved changes");
        Assert::AreEqual ((size_t) 1, files.size(), L"one recovered copy");

        AssertSucceeded (WozLoader::Load (files.at (wozPath), recovered));

        Assert::IsTrue (GetCells (recovered, quarterTrack) == cells, L"the recovered copy must have the cells written to the disk");
    }



    //  Writes at the half track in the middle of the gap after a sector, so the
    //  stretch erased from the whole tracks beside it has no cell of a field.
    static void  CheckGapWriteGoesToAWoz (const string & path, DiskFormat format, const vector<Byte> & file)
    {
        static constexpr size_t  kCount = 16;
        DiskImage                image;
        vector<LocatedField>     fields;
        size_t                   data   = 0;
        size_t                   first  = 0;
        size_t                   last   = 0;

        image.LoadFromBytes (format, file, path);
        Assert::IsTrue (image.IsLoaded());

        fields = Fixtures::LocateFields (image, Fixtures::kDriveTrack);
        data   = (size_t) Fixtures::FindAddress (fields, fields.front().kind, Fixtures::kDriveSector).pairedField;
        first  = fields[data].endCell;
        last   = fields[data + 1].startCell;

        Assert::IsTrue (first + 3 * kCount <= last, L"the gap must have room for the write");

        CheckCellsGoToAWoz (path, format, file, Fixtures::kHalfTrack, first + (last - first - kCount) / 2, kCount);
    }



    TEST_METHOD (ADskWithAHalfTrackWriteInAGap_IsSavedAsAWoz)
    {
        CheckGapWriteGoesToAWoz ("half.dsk", DiskFormat::Dsk, Fixtures::MakeSixteenSectorBytes());
    }



    TEST_METHOD (AThirteenSectorDiskWithAHalfTrackWriteInAGap_IsSavedAsAWoz)
    {
        CheckGapWriteGoesToAWoz ("half.d13", DiskFormat::D13, Fixtures::MakeThirteenSectorBytes());
    }



    TEST_METHOD (ANibWithAWriteAtTrack36_IsSavedAsAWoz)
    {
        CheckCellsGoToAWoz ("past.nib", DiskFormat::Nib, MakeFile (NibbleImageCodec::Serialize), kTrack36, 0, kCellsAtTrack36);
    }



    TEST_METHOD (ADskWithAWriteAtTrack36_IsSavedAsAWoz)
    {
        CheckCellsGoToAWoz ("past.dsk", DiskFormat::Dsk, Fixtures::MakeSixteenSectorBytes(), kTrack36, 0, kCellsAtTrack36);
    }



    TEST_METHOD (AThirteenSectorDiskWithAWriteAtTrack36_IsSavedAsAWoz)
    {
        CheckCellsGoToAWoz ("past.d13", DiskFormat::D13, Fixtures::MakeThirteenSectorBytes(), kTrack36, 0, kCellsAtTrack36);
    }



    //  Loading a file into the same image again, after a write at a half track
    //  added a slot to it.
    TEST_METHOD (ANibLoadedAgainAfterAHalfTrackWrite_HasNoTrack35)
    {
        DiskImage     image;
        vector<Byte>  file = MakeFile (NibbleImageCodec::Serialize);

        image.LoadFromBytes (DiskFormat::Nib, file, "half.nib");
        WriteHalfTrack      (image);
        image.LoadFromBytes (DiskFormat::Nib, file, "half.nib");

        Assert::IsTrue   (image.IsLoaded());
        Assert::AreEqual (DiskImage::kDefaultTrackCount, image.GetTrackCount(), L"the slots of the reloaded disk");
        Assert::AreEqual (-1, image.ResolveQuarterTrack (kTrack35), L"track 35 must have no data");
    }



    TEST_METHOD (ADskWithAHalfTrackWrite_IsSavedAsAWoz)
    {
        CheckSaveGoesToAWoz ("half.dsk", DiskFormat::Dsk, Fixtures::MakeSixteenSectorBytes());
    }



    TEST_METHOD (ANibWithAHalfTrackWrite_IsSavedAsAWoz)
    {
        CheckSaveGoesToAWoz ("half.nib", DiskFormat::Nib, MakeFile (NibbleImageCodec::Serialize));
    }



    TEST_METHOD (AFortyTrackAppWithAHalfTrackWrite_IsSavedAsAWoz)
    {
        CheckSaveGoesToAWoz ("half.app", DiskFormat::App, MakeFile (TrackstarImageCodec::Serialize));
    }



    TEST_METHOD (AnEightyTrackAppWithAHalfTrackWrite_IsSavedToItsFile)
    {
        DiskImageStore  store;
        Files           files;
        DiskImage     * mounted = nullptr;
        DiskImage       saved;
        const string    path    = "half.app";

        Mount (store, path, DiskFormat::App, MakeEightyTrackApp(), files);

        mounted = store.GetImage (kSlot, kDrive);
        WriteHalfTrack (*mounted);

        AssertSucceeded  (store.GetFlusher().Flush (kSlot, kDrive));
        Assert::AreEqual ((size_t) 1, files.size());

        saved.LoadFromBytes (DiskFormat::App, files.at (path), path);

        Assert::IsTrue (ReadAt (saved, Fixtures::kHalfTrack)[Fixtures::kDriveSector] == vector<Byte> (DiskFieldFormat::kSectorBytes, kHalfFill), L"the sector written at the half track");
    }



    //  A write of a whole turn on a whole track, as a format does, erases the
    //  half track, so the file can store everything on the disk again.
    TEST_METHOD (ANibWhoseHalfTrackWasErased_IsSavedToItsFile)
    {
        DiskImageStore     store;
        Files              files;
        DiskImage        * mounted = nullptr;
        Disk2NibbleEngine  drive;
        size_t             cell    = 0;
        const string       path    = "half.nib";

        Mount (store, path, DiskFormat::Nib, MakeFile (NibbleImageCodec::Serialize), files);

        mounted = store.GetImage (kSlot, kDrive);
        WriteHalfTrack (*mounted);

        drive.SetDiskImage    (mounted);
        drive.SetMotorOn      (true);
        drive.SetCurrentTrack (Fixtures::kHalfTrack - kReach);
        drive.SetWriteMode    (true);

        for (cell = 0; cell <= mounted->GetTrackBitCount (Fixtures::kDriveTrack); cell++)
        {
            (void) drive.StepCell (true, 1);
        }

        drive.SetWriteMode (false);

        AssertSucceeded  (store.GetFlusher().Flush (kSlot, kDrive));
        Assert::AreEqual ((size_t) 1, files.size());
        Assert::IsTrue   (files.contains (path));
    }


    static vector<Byte>  MakeWoz()
    {
        DiskImage     built;
        vector<Byte>  file;

        AssertSucceeded (Nibblizer::NibblizeDsk (Fixtures::MakeSixteenSectorBytes(), built));
        AssertSucceeded (WozLoader::Serialize (built, file));

        return file;
    }



    //  The disk is ejected at the end of a sector's data field, with the drive
    //  in write mode. The saved file must have the cells it has when write
    //  mode goes off before the save, on the written track and those beside it.
    static void  CheckEjectDuringAWrite (const string & path, DiskFormat format, const vector<Byte> & file, int quarterTrack)
    {
        Disk2NibbleEngine     drive;
        DiskImageStore        store;
        Files                 files;
        DiskImage             before;
        DiskImage             ended;
        DiskImage             expected;
        DiskImage             saved;
        vector<Byte>          endedFile;
        vector<Byte>          sector (DiskFieldFormat::kSectorBytes, kHalfFill);
        vector<LocatedField>  fields;
        size_t                start = 0;
        int                   slot  = 0;
        int                   at    = 0;

        before.LoadFromBytes (format, file, path);
        ended.LoadFromBytes  (format, file, path);

        slot   = ended.ResolveWholeTrack (Fixtures::kDriveTrack);
        fields = Fixtures::LocateFields (ended, slot);
        start  = Fixtures::GetWriteStart (ended, slot, fields, Fixtures::kDos33Write.kind, Fixtures::kDriveSector);

        Fixtures::WriteAtQuarterTrack (ended, quarterTrack, start, Fixtures::kDos33Write, sector);
        AssertSucceeded (ended.Serialize (endedFile));
        expected.LoadFromBytes (format, endedFile, path);

        Mount (store, path, format, file, files);

        drive.SetDiskImage         (store.GetImage (kSlot, kDrive));
        drive.SetMotorOn           (true);
        drive.SetCurrentTrack      (quarterTrack);
        Fixtures::LatchGuestSector (drive, start, Fixtures::kDos33Write, sector);
        store.Eject                (kSlot, kDrive);
        drive.SetDiskImage         (nullptr);

        Assert::IsFalse (store.IsMounted (kSlot, kDrive), L"the drive is empty");
        saved.LoadFromBytes (format, files.at (path), path);

        for (at = quarterTrack - kReach; at <= quarterTrack + kReach; at += kReach)
        {
            if (before.ResolveQuarterTrack (at) >= 0)
            {
                Assert::IsTrue (GetCells (saved, at) == GetCells (expected, at), std::format (L"quarter track {} of the saved file", at).c_str());
            }
        }

        Assert::IsFalse (GetCells (expected, quarterTrack) == GetCells (before, quarterTrack), L"the write must change the disk");
    }



    TEST_METHOD (AnEjectDuringAHalfTrackWrite_SavesTheTracksBesideItErased)
    {
        CheckEjectDuringAWrite ("half.woz", DiskFormat::Woz, MakeWoz(), Fixtures::kHalfTrack);
    }



    TEST_METHOD (AnEjectDuringAHalfTrackWriteToAnApp_SavesTheTracksBesideItErased)
    {
        CheckEjectDuringAWrite ("half.app", DiskFormat::App, MakeEightyTrackApp(), Fixtures::kHalfTrack);
    }



    //  The image is saved every kSaveCells cells of a write and after its last
    //  cell, with the drive in write mode throughout. The written track and
    //  those beside it must have the same cells as when write mode goes off and
    //  nothing is saved during the write.
    static void  CheckSavesDuringAWrite (DiskFormat format, const vector<Byte> & file, int quarterTrack)
    {
        static constexpr size_t  kSaveCells = 8;

        Disk2NibbleEngine     drive;
        DiskImage             image;
        DiskImage             whole;
        vector<Byte>          sector (DiskFieldFormat::kSectorBytes, kHalfFill);
        vector<Byte>          written;
        vector<Byte>          beside;
        vector<LocatedField>  fields;
        size_t                start     = 0;
        size_t                count     = Fixtures::GetWriteLength (Fixtures::kDos33Write, sector);
        size_t                cell      = 0;
        size_t                different = 0;
        int                   slot      = 0;
        int                   at        = 0;

        image.LoadFromBytes (format, file, "disk");
        whole.LoadFromBytes (format, file, "disk");

        slot   = whole.ResolveWholeTrack (Fixtures::kDriveTrack);
        fields = Fixtures::LocateFields (whole, slot);
        start  = Fixtures::GetWriteStart (whole, slot, fields, Fixtures::kDos33Write.kind, Fixtures::kDriveSector);

        Fixtures::WriteAtQuarterTrack (whole, quarterTrack, start, Fixtures::kDos33Write, sector);
        written = GetCells (whole, quarterTrack);

        drive.SetDiskImage    (&image);
        drive.SetMotorOn      (true);
        drive.SetCurrentTrack (quarterTrack);

        while (drive.GetBitPosition() != start)
        {
            (void) drive.StepCell (false, 0);
        }

        for (cell = 0; cell < count; cell++)
        {
            (void) drive.StepCell (true, written[(start + cell) % written.size()]);

            if ((cell + 1) % kSaveCells == 0 || cell + 1 == count)
            {
                image.CommitPendingWrite();
            }
        }

        Assert::IsTrue (GetCells (image, quarterTrack) == written, L"the written track");

        for (at = quarterTrack - kReach; at <= quarterTrack + kReach; at += 2 * kReach)
        {
            written   = GetCells (whole, at);
            beside    = GetCells (image, at);
            different = 0;

            Assert::AreEqual (written.size(), beside.size());

            for (cell = 0; cell < written.size(); cell++)
            {
                different += (written[cell] != beside[cell]) ? 1 : 0;
            }

            Assert::AreEqual ((size_t) 0, different, std::format (L"{} cells differ at quarter track {}", different, at).c_str());
            Assert::IsTrue (ReadAt (image, at) == ReadAt (whole, at), std::format (L"the sectors at quarter track {}", at).c_str());
        }
    }



    TEST_METHOD (AWozSavedDuringAHalfTrackWrite_MatchesOneSavedAfterIt)
    {
        CheckSavesDuringAWrite (DiskFormat::Woz, MakeWoz(), Fixtures::kHalfTrack);
    }



    TEST_METHOD (AnAppSavedDuringAHalfTrackWrite_MatchesOneSavedAfterIt)
    {
        CheckSavesDuringAWrite (DiskFormat::App, MakeEightyTrackApp(), Fixtures::kHalfTrack);
    }



    TEST_METHOD (ANibSavedDuringAWrite_MatchesOneSavedAfterIt)
    {
        CheckSavesDuringAWrite (DiskFormat::Nib, MakeFile (NibbleImageCodec::Serialize), Fixtures::kHalfTrack - kReach);
    }
};
