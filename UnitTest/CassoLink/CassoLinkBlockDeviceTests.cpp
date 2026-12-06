#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBlockDeviceTests
//
//  The requests a block device's read is made in: on a 3.5-inch disk, runs
//  that end on a track or a side; on any other device, or with a module
//  that sends each block as it is read, every block of the request.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkBlockDeviceTests)
{
public:

    static CassoLinkBlockDevice  Device (uint32_t blocks, Byte runBlocks)
    {
        CassoLinkBlockDevice  device;

        device.blocks    = blocks;
        device.runBlocks = runBlocks;

        return device;
    }



    TEST_METHOD (Disk800K_RunsEndOnASideOrATrack)
    {
        CassoLinkBlockDevice  device = Device (1600, 20);

        Assert::AreEqual ((Byte) 12, device.GetRunCount (0,    32));
        Assert::AreEqual ((Byte) 7,  device.GetRunCount (5,    32));
        Assert::AreEqual ((Byte) 20, device.GetRunCount (736,  32));
        Assert::AreEqual ((Byte) 3,  device.GetRunCount (736,  3));
        Assert::AreEqual ((Byte) 16, device.GetRunCount (1584, 255));
    }



    TEST_METHOD (HardDisk_AndAModuleWithNoRuns_TakeTheBlocksAskedFor)
    {
        Assert::AreEqual ((Byte) 255, Device (65535, 20).GetRunCount (0,    255));
        Assert::AreEqual ((Byte) 32,  Device (1600,  0).GetRunCount  (0,    32));
        Assert::AreEqual ((Byte) 4,   Device (65535, 20).GetRunCount (65531, 255));
        Assert::AreEqual ((Byte) 0,   Device (1600,  20).GetRunCount (1600, 32));
    }
};
