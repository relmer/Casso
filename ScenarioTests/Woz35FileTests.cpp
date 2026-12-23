#include "Pch.h"
#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "Woz35Builder.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Woz35FileTests
//
//  A file put on a ProDOS volume in a 3.5-inch WOZ image, through the session
//  that Casso Explorer and the disk command edit an image with.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Woz35FileTests)
{
public:

    static constexpr const char *  kImagePath = "C:\\disks\\work.woz";
    static constexpr const char *  kHostFile  = "C:\\build\\data.bin";


    TEST_METHOD (Put_WritesAFileToA35InchWoz)
    {
        constexpr size_t  kVolumeBytes = 800 * 512;    // one side
        constexpr size_t  kFileBytes   = 1024;

        FakeDiskFileIo      io;
        CommandLineOptions  options;
        DiskCommandResult   result;
        std::vector<Byte>   blocks (kVolumeBytes, 0);
        std::vector<Byte>   contents (kFileBytes);
        std::vector<Byte>   sectors;
        SectorDecodeReport  report;
        FilePayload         read;



        for (size_t i = 0; i < contents.size(); i++)
        {
            contents[i] = (Byte) (i * 11 + (i >> 8));
        }

        AssertSucceeded (ProDosSkeleton::Write (blocks, "WORK"));

        io.files[kImagePath]  = Woz35Builder::Build (blocks);
        io.stamps[kImagePath] = FileStamp { io.files[kImagePath].size(), 100 };
        io.files[kHostFile]   = contents;
        io.stamps[kHostFile]  = FileStamp { contents.size(), 100 };

        options.subcommand          = CommandLineOptions::Subcommand::Disk;
        options.disk.command        = CommandLineOptions::DiskOptions::Command::Put;
        options.disk.imagePath      = kImagePath;
        options.disk.hostFile       = kHostFile;
        options.disk.path           = "DATA";
        options.disk.typeName       = "BIN";
        options.disk.loadAddress    = 0x2000;
        options.disk.hasLoadAddress = true;

        {
            DiskCommandRunner  runner (io);

            result = runner.Run (options);
        }

        Assert::AreEqual (DiskCommandResult::kClean, result.exitStatus);

        AssertSucceeded (VolumeImage::Load (io.files[kImagePath], kImagePath, sectors, report));

        ProDosVolume  volume (sectors);

        AssertSucceeded (volume.Read (FilePath::Parse ("DATA"), read));
        Assert::IsTrue  (read.bytes == contents);
    }
};
