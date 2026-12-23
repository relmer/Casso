#include "Pch.h"

#include "../EhmTestHelper.h"
#include "BlockLinkRig.h"
#include "CassoLinkNetworkRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UthernetBlockTests
//
//  Disks read through an Uthernet II in slot 3: an HD20SC's blocks on an
//  enhanced //e, with the block module built for the W5100, and a floppy's
//  track on a ][ plus that boots the link disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UthernetBlockTests)
{
public:

    static constexpr size_t    kBlock     = BlockLinkRig::kBlock;
    static constexpr uint32_t  kFileBlock = 246;
    static constexpr uint32_t  kHalfEmpty = 16;
    static constexpr Byte      kRun       = 20;



    //  Two runs of the volume's blocks, its free blocks random when `random`
    //  is set, read with each block's CRC when `crc` is set and compared with
    //  the image: the boot block and the volume directory, then free blocks
    //  on both sides of block 256, where the block number's second byte
    //  changes. Each run is longer than the module's RUNMAX, so the module
    //  reads and sends it in two parts.
    //
    //  The first halves of the kHalfEmpty random blocks from kFileBlock are
    //  zeros, so each is sent as a Block runs packet of about half a block.
    //  Together those packets are longer than the card's 4K transmit buffer,
    //  so some start too near its end to be written there whole.
    static void  ReadThroughTheCard (bool random, bool crc)
    {
        std::vector<Byte>  volume = BlockLinkRig::MakeVolume ("UTHERBLK", random, BlockLinkRig::kBlocks20MB);



        for (uint32_t block = kFileBlock; random && block < kFileBlock + kHalfEmpty; block++)
        {
            std::fill_n (volume.begin() + (ptrdiff_t) (block * kBlock), kBlock / 2, (Byte) 0);
        }

        UthernetLinkRig       rig (volume);
        CassoLinkBlockDevice  device;

        rig.host->SetBlockCrc (crc);
        device = BlockLinkRig::ListOne (*rig.host, LinkChip::W5100);

        rig.ReadsAsTheVolume (device, volume, 0,          kRun);
        rig.ReadsAsTheVolume (device, volume, kFileBlock, kRun);
    }



    TEST_METHOD (AHardDisk_IsReadThroughAnUthernetII)
    {
        ReadThroughTheCard (true, true);
    }



    //  An empty volume's blocks are sent as runs.
    TEST_METHOD (AnEmptyVolume_IsReadThroughAnUthernetII)
    {
        ReadThroughTheCard (false, true);
    }



    //  With no CRC, the default of a link over Ethernet.
    TEST_METHOD (AHardDisk_IsReadThroughAnUthernetII_WithNoCrc)
    {
        ReadThroughTheCard (true, false);
    }



    TEST_METHOD (AnApple2Plus_BootsTheLinkDisk_AndReadsATrack_ThroughAnUthernetII)
    {
        static constexpr Byte  kTrack = 17;

        UthernetLinkRig  rig ("Apple2Plus");



        AssertSucceeded (rig.host->PromptReady());
        Assert::IsTrue (rig.ReadTrack (kTrack) == rig.ImageTrack (kTrack), L"drive 2's track through the Uthernet II");
    }
};