#include "Pch.h"

#include "EhmTestHelper.h"
#include "BlockCountRig.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/HfsVolume.h"
#include "Machines/Apple2/Common/HfsWriter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCountTests
//
//  The blocks a 1 GB HFS volume reads and writes on a storage card, counted
//  by BlockCountRig. The counts for smaller volumes are in the unit test
//  class BlockReadCountTests.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockCountTests)
{
public:

    static constexpr size_t  kGigabyte = 1024ull * 1024 * 1024;

    //  A 1 GB HFS volume with files in its root.
    TEST_METHOD (OneGigabyteHfs_ListsAndCopiesInFewerThan64Blocks)
    {
        std::vector<Byte>  image;



        AssertSucceeded (HfsWriter::Format (image, kGigabyte / IBlockStore::kBlockBytes, "Big"));

        for (size_t i = 0; i < 8; i++)
        {
            HfsVolume          volume (image);
            std::vector<Byte>  next;

            AssertSucceeded (volume.Write (FilePath::Parse (std::format ("File {}", i)), BlockCountRig::MakeFile (BlockCountRig::kFileBytes * (i + 1), (Byte) i), next));
            image = std::move (next);
        }

        BlockCountRig::CountOnCard (std::move (image), "1 GB HFS", "New File", [] (const BlockImage & blocks) { return std::make_unique<HfsVolume> (blocks); });
    }
};
