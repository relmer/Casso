#include "Pch.h"
#include "CiderPressFixture.h"
#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/Blocks/BlockMapBuilder.h"
#include "Devices/Disk/Inspector/Blocks/BlockRepair.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockModeTests
//
//  The disk inspector's block mode over CiderPress II's ProDOS, HFS,
//  Apple Pascal, partitioned and 800K DOS images: the loader in each file
//  system's boot blocks, and each volume's verdict with no repair to make.
//  The checks of the map are in the unit test class BlockModeVolumeTests.
//  The disks come from scripts/FetchCiderPressTestFiles.ps1, and a missing
//  disk is a failure.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockModeTests)
{
public:

    static constexpr int64_t  kTime = 1'700'000'000;


    //  The image as file "image.po" of a fake file system, opened in block mode.
    static void OpenModel (const std::vector<Byte> & bytes, FakeDiskFileIo & io, BlockInspectorModel & model)
    {
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        io.files["image.po"]  = bytes;
        io.stamps["image.po"] = { bytes.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "image.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));
    }


    TEST_METHOD (BootBlocks_HaveTheLoaderOfEachFileSystem)
    {
        static const std::pair<const char *, LPCWSTR>  s_kCases[] =
        {
            { "prodos/simple-sparse.po",  L"ProDOS 8 v2.0.3"     },
            { "pascal/Apple Pascal1.po",  L"Apple Pascal loader" },
            { "hfs/simple-gsos.po",       L"None"                },
        };

        uint32_t  inner = 0;



        for (const auto & [image, loader] : s_kCases)
        {
            FakeDiskFileIo       io;
            BlockInspectorModel  model;

            OpenModel (CiderPressFixture::RequireExpanded (image), io, model);
            Assert::AreEqual (std::wstring (loader), model.FindMap (0, inner)->bootLoader, TextEncoding::Utf8ToWide (image).c_str());
        }
    }


    //  Each volume of one image of each file system, container and partition
    //  layout: ProDOS, 2IMG, Apple Pascal, HFS, Disk Copy 4.2, the 800K DOS
    //  3.3 layouts, DOS Master and a partitioned hard disk.
    TEST_METHOD (StockImages_EveryVolumeIsOkAndNeedsNoRepair)
    {
        static const char * const  s_kImages[] =
        {
            "prodos/simple-sparse.po",
            "2img/prodos-disk.2mg",
            "pascal/Apple Pascal1.po",
            "hfs/simple-gsos.po",
            "diskcopy/Installer Disk 1.image",
            "dos800/AmDOS-sample.po.gz",
            "dos800/OzDOS-sample.po.gz",
            "dos800/UniDOS-sample.po.gz",
            "dos.master/dm-400x2+.po.gz",
            "turducken/MultiPart.hdv",
        };

        int  checked = 0;



        for (const char * image : s_kImages)
        {
            FakeDiskFileIo       io;
            BlockInspectorModel  model;
            std::wstring         name = TextEncoding::Utf8ToWide (image);

            OpenModel (CiderPressFixture::RequireExpanded (image), io, model);
            Assert::IsTrue (model.GetVolumeCount() > 0, (name + L" has a volume").c_str());

            for (int volume = 0; volume < model.GetVolumeCount(); volume++)
            {
                const BlockMap     & map     = model.GetVolumeMap (volume);
                FileSystemVerdict    verdict = BlockRepair::GetVerdict (map);
                RepairPlan           plan    = model.PlanRepair (volume, {});
                std::wstring         line    = std::format (L"{} volume {} ({}): verdict {}, plan: {}\n", name, volume, BlockContentsTree::GetFileSystemName (map.fileSystem),
                                                            (int) verdict, plan.canRepair ? std::to_wstring (plan.changes.size()) + L" changes" : plan.reason);

                for (const BlockCount & count : map.counts)
                {
                    line += L"    " + count.finding + L"\n";
                }

                for (const RepairChange & change : plan.changes)
                {
                    line += L"    " + change.problem + L"\n";
                }

                Logger::WriteMessage (line.c_str());

                //  DOS Master's larger DOS image is in track 3 and the second
                //  half of track 4 of its first DOS volume, after its ProDOS
                //  volume: sectors that aren't in any file and that the VTOC
                //  marks used.
                if (name == L"dos.master/dm-400x2+.po.gz" && volume == 1)
                {
                    Assert::IsTrue   (verdict == FileSystemVerdict::Suspect, line.c_str());
                    Assert::AreEqual ((size_t) 1, plan.changes.size(), line.c_str());
                    Assert::AreEqual (std::wstring (L"unowned"), plan.changes[0].key);
                }
                else
                {
                    Assert::IsTrue  (verdict == FileSystemVerdict::Ok, line.c_str());
                    Assert::IsFalse (plan.canRepair, line.c_str());
                }

                checked++;
            }
        }

        Logger::WriteMessage (std::format ("{} volumes checked\n", checked).c_str());
    }
};
