#include "Pch.h"

#include "CardBootRig.h"
#include "../EmuTests/GuestProgramRig.h"
#include "../EmuTests/ProDosMliGuest.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/StockDisk800K.h"
#include "Machines/Apple2/Common/VolumeIntegrityReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ScsiProDosTests
//
//  ProDOS on two hard disks on one SCSI card, through Apple's firmware. The
//  disk's STARTUP program creates a directory on the disk it booted from and
//  catalogs the other one. CardBootTests has the boots without an operating
//  system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ScsiProDosTests)
{
public:

    TEST_METHOD (GuestWritesReachTheImage_AndTwoIdsAreOnline)
    {
        constexpr const char *  kSecondPath = "C:\\disks\\second.po";
        constexpr const char *  kDirectory  = "CASSODIR";
        constexpr int           kSecondId   = 5;

        FakeDiskFileIo          io;
        std::vector<Byte>       volume = GuestProgramRig::MakeProDosDisk();
        std::vector<Byte>       after;
        VolumeListing           listing;
        VolumeIntegrityReport   report;
        TestMachine::BlockCard  card   = CardBootRig::MakeScsiCard (CardBootRig::kDiskPath, false);



        GuestProgramRig::WriteProDosBasic (volume, "STARTUP", std::format ("10 PRINT CHR$(4)\"CREATE {}\"\n"
                                                                           "20 PRINT CHR$(4)\"CAT /SECOND\"\n"
                                                                           "30 {}\n", kDirectory, GuestProgramRig::kSign));

        CardBootRig::AddDisk (io, ProDosMliGuest::ToHardDisk (volume));
        CardBootRig::AddDisk (io, ProDosMliGuest::ToHardDisk (ProDosVolumeFixtures::MakeVolume ("SECOND")), kSecondPath);

        card.ports[kSecondId].device = kpszHd20scDevice;
        card.ports[kSecondId].image  = kSecondPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { card }, io);

        CardBootRig::PowerOn            (machine);
        GuestProgramRig::RunUntilSigned (machine, L"STARTUP creates the directory and catalogs the second disk");

        Assert::IsTrue  (GuestRun::IsOnScreen (machine, "/SECOND"), L"the hard disk at ID 5 is online");
        AssertSucceeded (machine.GetRefs().scsiCards[0]->GetTarget (CardBootRig::kScsiId).GetMedia().Flush());

        after = io.files[CardBootRig::kDiskPath];
        after.resize (GuestSession::kImageBytes);
        StockDisk800K::ToDosOrder (std::vector<Byte> (after), after);

        AssertSucceeded (ProDosVolume (after).Enumerate (listing));
        AssertSucceeded (ProDosVolume (after).BuildIntegrityReport (report));

        Assert::IsTrue (std::ranges::any_of (listing.entries, [kDirectory] (const FileEntry & entry) { return entry.name == kDirectory && entry.isDirectory; }),
                        L"the guest's directory is in the image");
        Assert::IsTrue (report.IsClean(), L"the volume is clean after the guest's write");
    }
};
