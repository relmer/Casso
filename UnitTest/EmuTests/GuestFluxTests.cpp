#include "Pch.h"

#include "../EhmTestHelper.h"
#include "BootMarker.h"
#include "DiskRunnerFixtures.h"
#include "FakeDiskFileIo.h"
#include "FluxTestImages.h"
#include "GuestSectorRig.h"
#include "TestMachine.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestFluxTests
//
//  Flux tracks, as a 6502 reads and writes them through the drive.
//
//  The cells of the flux tracks are alternately 3% long and 3% short, as on a
//  disk written on a drive that ran slow and then fast.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestFluxTests)
{
public:

    static constexpr int     kFileTrack   = 18;
    static constexpr size_t  kStretchBits = 3000;
    static constexpr double  kSpeedSpread = 1.03;

    static constexpr const char *  kImagePath = "flux.woz";
    static constexpr const char *  kName      = "PROG";
    static constexpr const char *  kSavedName = "FLUXTEST";



    //  A DOS 3.3 disk as a WOZ 2.1 file, with flux in the catalog's track and
    //  the track DOS puts the first files on.
    static std::vector<Byte>  MakeFluxWoz (const std::vector<Byte> & disk)
    {
        DiskImage                       bits;
        std::vector<WozSyntheticTrack>  tracks;
        std::vector<Byte>               woz;



        AssertSucceeded (Nibblizer::NibblizeDsk (disk, bits));

        for (int t = 0; t < NibbleFormat::kTrackCount; t++)
        {
            WozSyntheticTrack  track;
            size_t             count = bits.GetTrackBitCount (t);



            track.isFlux        = IsFluxExpected (t);
            track.bitCount      = count;
            track.data          = bits.GetTrackBits (t);
            track.quarterTracks = { t * DiskImage::kQuarterTracksPerWholeTrack };

            if (track.isFlux)
            {
                track.data = FluxTestImages::BitsToFlux (bits.GetTrackBits (t), count,
                                 FluxTestImages::MakeAlternating (count, kStretchBits,
                                     FluxTestImages::kNominalCellTicks * kSpeedSpread,
                                     FluxTestImages::kNominalCellTicks / kSpeedSpread));
            }

            tracks.push_back (track);
        }

        AssertSucceeded (WozLoader::BuildSyntheticV21 (tracks, woz), L"the flux WOZ builds");

        return woz;
    }



    static bool  IsFluxExpected (int track)
    {
        return track == Dos33Skeleton::kVtocTrack || track == kFileTrack;
    }



    static void  AssertFluxTracks (const std::vector<Byte> & woz)
    {
        DiskImage  image;



        AssertSucceeded (WozLoader::Load (woz, image), L"the WOZ loads");

        for (int track : { Dos33Skeleton::kVtocTrack, kFileTrack })
        {
            int  slot = image.ResolveQuarterTrack (track * DiskImage::kQuarterTracksPerWholeTrack);



            Assert::IsTrue (slot >= 0 && image.GetTrackKind (slot) == TrackKind::Flux, std::format (L"track {} is a flux track", track).c_str());
        }
    }



    static void  Insert (TestMachine & machine, const std::vector<Byte> & woz)
    {
        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (GuestSectorRig::kSlot, GuestSectorRig::kDrive, kImagePath, DiskFormat::Woz, woz), L"the WOZ mounts");
    }



    //  Casso writes the drive's disk to its file, and the machine starts again
    //  with that file in the drive.
    static std::vector<Byte>  FlushAndInsertAgain (TestMachine & machine)
    {
        std::vector<Byte>  flushed;



        machine.GetDiskStore().SetFlushSink ([&flushed] (const std::string &, const std::vector<Byte> & bytes) { flushed = bytes; return S_OK; });
        AssertSucceeded (machine.GetDiskStore().GetFlusher().Flush (GuestSectorRig::kSlot, GuestSectorRig::kDrive), L"the disk is saved");
        machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        Assert::IsFalse (flushed.empty(), L"the save has the disk's bytes");
        Insert (machine, flushed);

        return flushed;
    }



    TEST_METHOD (AGuestReadsAndWritesFluxTracksAndTheSaveIsInTheFile)
    {
        TestMachine                      machine ("Apple2e");
        std::vector<Byte>                program = GuestSectorRig::MakePattern (0x3D);
        std::vector<Byte>                saved   = GuestSectorRig::MakePattern (0x5C);
        std::vector<Byte>                disk    = GuestSectorRig::AddBinary (GuestSectorRig::MakeEmptyDisk(), kName, program);
        std::unique_ptr<GuestSectorRig>  guest;



        Insert (machine, MakeFluxWoz (disk));
        guest = std::make_unique<GuestSectorRig> (machine);

        Assert::IsTrue (guest->ReadBinary (kName) == program, L"the guest reads a file from flux tracks");

        for (const GuestSectorRig::Address & sector : guest->WriteChanges (disk, GuestSectorRig::AddBinary (disk, kSavedName, saved)))
        {
            Assert::IsTrue (IsFluxExpected (sector.track), L"the guest writes only flux tracks");
        }

        AssertFluxTracks (FlushAndInsertAgain (machine));
        guest = std::make_unique<GuestSectorRig> (machine);

        Assert::IsTrue (guest->ReadBinary (kSavedName) == saved, L"the guest reads what it saved, from the file");
    }



    TEST_METHOD (AGuestReadsAFilePutOnAFluxDiskFromOutside)
    {
        TestMachine                      machine ("Apple2e");
        FakeDiskFileIo                   io;
        DiskCommandRunner                runner  (io);
        CommandLineOptions               options = DiskRunnerFixtures::MakePutOptions (kImagePath, DiskRunnerFixtures::kHostFile, kName);
        std::vector<Byte>                program = GuestSectorRig::MakePattern (0x3D);
        std::unique_ptr<GuestSectorRig>  guest;



        DiskRunnerFixtures::SeedFile (io, kImagePath, MakeFluxWoz (GuestSectorRig::MakeEmptyDisk()));
        DiskRunnerFixtures::SeedFile (io, DiskRunnerFixtures::kHostFile, program);

        options.disk.typeName       = "B";
        options.disk.loadAddress    = GuestSectorRig::kLoadAddress;
        options.disk.hasLoadAddress = true;

        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (options).exitStatus, L"the file goes on the flux disk");
        AssertFluxTracks (io.files[kImagePath]);

        Insert (machine, io.files[kImagePath]);
        guest = std::make_unique<GuestSectorRig> (machine);

        Assert::IsTrue (guest->ReadBinary (kName) == program, L"the guest reads the file, every byte");
    }



    //  A flux disk made by `disk create --flux --bootable`, booted by the
    //  drive's ROM and then written and read by the guest. The disk to copy the
    //  boot tracks from has only a boot program.
    TEST_METHOD (AFluxDiskMadeByCreateBootsAndTheGuestSavesOnIt)
    {
        constexpr const char *  kMaster  = "master.dsk";
        constexpr uint64_t      kBootCap = 10'000'000ULL;

        TestMachine                      machine ("Apple2e");
        FakeDiskFileIo                   io;
        DiskCommandRunner                runner  (io);
        CommandLineOptions               options = DiskRunnerFixtures::MakeCreate (kImagePath);
        std::vector<Byte>                saved   = GuestSectorRig::MakePattern (0x5C);
        std::vector<Byte>                disk;
        SectorDecodeReport               report;
        std::unique_ptr<GuestSectorRig>  guest;



        DiskRunnerFixtures::SeedFile (io, kMaster, BootMarker::MakeDisk (NibbleFormat::kImageByteSize));

        options.disk.bootable     = true;
        options.disk.bootableFrom = kMaster;
        options.disk.flux         = true;
        options.disk.fluxTracks   = "0,17,18";

        Assert::AreEqual (DiskCommandResult::kClean, runner.Run (options).exitStatus, L"create --flux --bootable succeeds");
        AssertFluxTracks (io.files[kImagePath]);

        Insert (machine, io.files[kImagePath]);
        BootMarker::RunUntilBooted (machine, kBootCap, L"the drive's ROM boots the flux disk");
        guest = std::make_unique<GuestSectorRig> (machine);

        AssertSucceeded (VolumeImage::Load (io.files[kImagePath], kImagePath, disk, report));
        (void) guest->WriteChanges (disk, GuestSectorRig::AddBinary (disk, kSavedName, saved));

        Assert::IsTrue (guest->ReadBinary (kSavedName) == saved, L"the guest reads the file it saved");
    }
};
