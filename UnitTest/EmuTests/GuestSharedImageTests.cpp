#include "Pch.h"

#include "../EhmTestHelper.h"
#include "GuestSectorRig.h"
#include "SharedImageRig.h"
#include "TestMachine.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestSharedImageTests
//
//  What a 6502 reads from a disk whose file was rewritten while it was in the
//  drive.
//
//  SharedImageReloadTests checks the store's side of a reload. The controller
//  has a raw pointer to the mounted image, so the store could report a reload
//  while the drive has the old disk, or freed memory. A test finds that only by
//  reading the disk from a guest.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestSharedImageTests)
{
public:

    TEST_METHOD (AProgramRebuiltOutsideTheEmulatorIsReadByTheRunningGuest)
    {
        constexpr const char *  kName       = "PROG";
        constexpr Byte          kFirstSeed  = 0x21;
        constexpr Byte          kSecondSeed = 0x5C;

        TestMachine                      machine ("Apple2e");
        DiskImageStore                 & store   = machine.GetDiskStore();
        std::unique_ptr<GuestSectorRig>  guest;
        std::vector<Byte>                empty   = GuestSectorRig::MakeEmptyDisk();
        std::vector<Byte>                first   = GuestSectorRig::AddBinary (empty, kName, GuestSectorRig::MakePattern (kFirstSeed));
        std::vector<Byte>                second  = GuestSectorRig::AddBinary (empty, kName, GuestSectorRig::MakePattern (kSecondSeed));
        ImageIdentity                    identity;
        int64_t                          nowMs   = 0;



        machine.PowerCycle();
        AssertSucceeded (store.MountFromBytes (GuestSectorRig::kSlot, GuestSectorRig::kDrive, SharedImageRig::kImagePath, DiskFormat::Dsk, first));
        guest = std::make_unique<GuestSectorRig> (machine);

        Assert::IsTrue (guest->ReadBinary (kName) == GuestSectorRig::MakePattern (kFirstSeed), L"the guest reads the first build");

        //  The build step runs again, over the mounted image.
        identity.recorded           = true;
        identity.stamp.sizeBytes    = second.size();
        identity.stamp.modifiedUnix = 999;

        store.SetImageReader    ([&second]   (const std::string &, std::vector<Byte> & bytes) { bytes = second; return S_OK; });
        store.SetIdentityReader ([&identity] (const std::string &) { return identity; });
        store.SetClock          ([&nowMs] () { return nowMs; });

        //  The intent of a build step with --on-change reload, which takes the
        //  new contents with the machine running.
        store.GetChangeMonitor().NoteExternalChange (SharedImageRig::kImagePath, ExternalChangeIntent::ReloadInPlace);
        nowMs += MountedImageState::kQuietPeriodMs;
        store.GetChangeMonitor().ApplyPendingReload();

        Assert::IsTrue (guest->ReadBinary (kName) == GuestSectorRig::MakePattern (kSecondSeed), L"the guest reads the second build, with no eject");
    }
};
