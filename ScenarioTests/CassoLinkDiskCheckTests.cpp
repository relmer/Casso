#include "Pch.h"

#include "CassoLink/Diagnostics/DiskCheckRunRig.h"
#include "CassoLink/CassoLinkProDosDisk.h"
#include "CassoLink/LinkProgram.h"
#include "FixtureProvider.h"
#include "GuestSession.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskCheckScenarioTests
//
//  The disk check before a format and verify on the disks that need fetched
//  files: the CassoLink disk, the DOS 3.3 System Master, the ProDOS User's Disk,
//  and a 13-sector disk. The disk must have no writes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkDiskCheckScenarioTests), public DiskCheckRunRig
{
public:

    TEST_METHOD (CassoLinkDisk_IsBlocked)
    {
        std::vector<Byte>  disk;



        AssertSucceeded (CassoLinkProDosDisk::Make (GuestSession::RequireProDosUsersDisk(), "Users.dsk", LinkShimOptions(), CassoLinkProDosDisk::k140KBlocks, disk));
        AssertBlocked (disk, DiskCheckBlocked::CassoLink);
    }


    TEST_METHOD (Dos33SystemMaster_IsBlocked)
    {
        AssertBlocked (GuestSession::RequireDos33Master(), DiskCheckBlocked::Dos33SystemMaster);
    }


    TEST_METHOD (ProDosUsersDisk_IsBlocked)
    {
        AssertBlocked (GuestSession::RequireProDosUsersDisk(), DiskCheckBlocked::ProDosUsersDisk);
    }


    TEST_METHOD (ThirteenSectorDisk_IsConfirmed_AndDeclinedWritesNothing)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  woz;
        ProgramRig         rig (std::vector<Byte> {});



        AssertSucceeded (fixtures.OpenFixture ("CiderPress/woz/dos32master_2.woz", woz));
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (ProgramRig::kSlot, 0, "", DiskFormat::Woz, woz));
        rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->SetWriteProtected (false);

        AssertDeclined (rig, "a 13-sector DOS 3.2 disk");
    }
};
