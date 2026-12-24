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
};
