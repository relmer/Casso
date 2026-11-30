#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Blocks/BlockComparison.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Ui/DiskInspector/Blocks/BlockDifferenceText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferenceTests
//
//  A comparison's blocks that differ: one block compared byte by byte, the
//  dates a comparison can ignore, and the rows, kinds and filters of block
//  mode's Differences list, over images in a fake file system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockDifferenceTests)
{
public:

    static constexpr size_t    kBlockBytes = 512;
    static constexpr size_t    k800KBlocks = 1600;
    static constexpr int64_t   kTime       = 1'700'000'000;
    static constexpr uint32_t  kDirectory  = 2;
    static constexpr uint32_t  kFreeBlock  = 1500;

    static vector<Byte> MakeProDos()
    {
        vector<Byte>  buffer (k800KBlocks * kBlockBytes, 0);
        vector<Byte>  next;
        FilePayload   payload;



        AssertSucceeded (ProDosSkeleton::Write (buffer, "BLOCKS"));

        payload.bytes.assign (300, 0x5A);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("SEED"), payload, next));

        return next;
    }


    static void Seed (FakeDiskFileIo & io, const std::string & path, const vector<Byte> & bytes)
    {
        io.files[path]  = bytes;
        io.stamps[path] = { bytes.size(), kTime };
    }


    //  a.po opened, compared with b.po.
    static void Compare (FakeDiskFileIo & io, const vector<Byte> & a, const vector<Byte> & b, BlockInspectorModel & model)
    {
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        Seed (io, "a.po", a);
        Seed (io, "b.po", b);

        AssertSucceeded (BlockImageFile::Open (io, "a.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));
        AssertSucceeded (BlockImageFile::Open (io, "b.po", file, error));
        AssertSucceeded (model.CompareWith (std::move (file)));
    }


    //  The offset in the volume directory's key block of SEED's modified
    //  date, from the block's fields.
    static uint32_t FindModifiedDate (BlockInspectorModel & model)
    {
        BlockInspectorModel::Block  bytes = {};
        vector<BlockField>          fields;



        AssertSucceeded (model.ReadBlock (kDirectory, bytes));
        model.GetFields (kDirectory, bytes, fields);

        for (const BlockField & field : fields)
        {
            if (field.isDate && field.label.find (L"SEED") != std::wstring::npos && field.label.ends_with (L"modified"))
            {
                return field.offset;
            }
        }

        Assert::Fail (L"SEED's entry has no modified date");

        return 0;
    }


    static BlockDifferenceItem MakeItem (uint32_t block, const std::wstring & file, const std::wstring & kind)
    {
        BlockDifferenceItem  item;



        item.block = block;
        item.file  = file;
        item.kind  = kind;

        return item;
    }

    TEST_METHOD (TryCompare_CountsTheBytesThatDifferAndTheFirst)
    {
        std::array<Byte, kBlockBytes>  mine   = {};
        std::array<Byte, kBlockBytes>  theirs = {};
        BlockDifference                difference;



        Assert::IsFalse (BlockComparison::TryCompare (7, mine, theirs, {}, difference), L"the same bytes don't differ");

        theirs[0x40]  = 1;
        theirs[0x1FF] = 2;

        Assert::IsTrue   (BlockComparison::TryCompare (7, mine, theirs, {}, difference));
        Assert::AreEqual (7u, difference.block);
        Assert::AreEqual (2u, difference.byteCount);
        Assert::AreEqual (0x40u, difference.firstByte);
        Assert::IsFalse  (difference.isDateOnly, L"no byte is in a date");
        Assert::AreEqual (std::wstring (L"2 bytes differ, first at +$040"), BlockComparison::FormatDetails (difference));
    }


    TEST_METHOD (TryCompare_IsDateOnlyWhenEveryByteIsInADate)
    {
        std::array<Byte, kBlockBytes>  mine   = {};
        std::array<Byte, kBlockBytes>  theirs = {};
        vector<BlockField>             fields (2);
        BlockDifference                difference;



        fields[0].offset = 0x20;
        fields[0].length = 4;
        fields[0].isDate = true;
        fields[1].offset = 0x30;
        fields[1].length = 4;

        theirs[0x21] = 1;
        theirs[0x23] = 1;

        Assert::IsTrue (BlockComparison::TryCompare (0, mine, theirs, fields, difference));
        Assert::IsTrue (difference.isDateOnly);

        theirs[0x31] = 1;

        Assert::IsTrue  (BlockComparison::TryCompare (0, mine, theirs, fields, difference));
        Assert::IsFalse (difference.isDateOnly, L"a byte of a field that isn't a date differs too");
    }


    TEST_METHOD (Format_OneByteAndTheCounts)
    {
        BlockDifference  difference;



        difference.byteCount = 1;
        difference.firstByte = 0x1FF;

        Assert::AreEqual (std::wstring (L"1 byte differs, at +$1FF"), BlockComparison::FormatDetails (difference));
        Assert::AreEqual (std::wstring (L"1 difference"),            BlockComparison::FormatCount (1));
        Assert::AreEqual (std::wstring (L"3 differences"),           BlockComparison::FormatCount (3));
    }


    TEST_METHOD (IgnoringDates_LeavesOutABlockWhoseOnlyChangeIsADate)
    {
        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        vector<Byte>                     volume = MakeProDos();
        vector<Byte>                     other  = volume;
        uint32_t                         date   = 0;
        uint32_t                         block  = 0;
        std::wstring                     error;
        std::unique_ptr<BlockImageFile>  file;



        Seed (io, "a.po", volume);
        AssertSucceeded (BlockImageFile::Open (io, "a.po", file, error));
        AssertSucceeded (model.Open (std::move (file)));

        date = FindModifiedDate (model);

        other[kDirectory * kBlockBytes + date] ^= 0x01;
        other[kFreeBlock * kBlockBytes]        ^= 0x01;

        Compare (io, volume, other, model);

        Assert::AreEqual ((size_t) 2, model.CountDifferent());
        Assert::IsTrue   (model.IsDifferent (kDirectory));
        Assert::IsTrue   (model.GetDifferences()[0].isDateOnly);

        model.SetIgnoringDates (true);

        Assert::AreEqual ((size_t) 1, model.CountDifferent());
        Assert::IsFalse  (model.IsDifferent (kDirectory), L"its only change is a date");
        Assert::IsTrue   (model.FindDifference (true, block));
        Assert::AreEqual (kFreeBlock, block);
        Assert::AreEqual ((size_t) 1, BlockDifferenceText::BuildItems (model).size());
        Assert::AreEqual ((size_t) 2, model.GetDifferences().size(), L"the differences include the ones in dates");

        model.SetIgnoringDates (false);

        Assert::AreEqual ((size_t) 2, model.CountDifferent());
    }


    TEST_METHOD (BuildItems_HasTheFileTheKindAndTheDetails)
    {
        FakeDiskFileIo                io;
        BlockInspectorModel           model;
        vector<Byte>                  volume = MakeProDos();
        vector<Byte>                  other  = volume;
        uint32_t                      seed   = 0;
        vector<BlockDifferenceItem>   items;



        Compare (io, volume, volume, model);

        for (uint32_t block = 0; block < k800KBlocks && seed == 0; block++)
        {
            seed = model.GetOwners (block).find (L"SEED") != std::wstring::npos ? block : 0;
        }

        Assert::IsTrue (seed > 0, L"SEED has a block");

        other[seed * kBlockBytes + 0x40] ^= 0xFF;
        other[seed * kBlockBytes + 0x41] ^= 0xFF;
        other[kFreeBlock * kBlockBytes]  ^= 0xFF;

        Compare (io, volume, other, model);
        items = BlockDifferenceText::BuildItems (model);

        Assert::AreEqual ((size_t) 2, items.size());
        Assert::AreEqual (seed, items[0].block);
        Assert::AreEqual (std::wstring (L"SEED"), items[0].file);
        Assert::AreEqual (std::wstring (BlockMap::GetRoleName (model.GetRole (seed))), items[0].kind);
        Assert::AreEqual (std::wstring (L"2 bytes differ, first at +$040"), items[0].details);
        Assert::AreEqual (kFreeBlock, items[1].block);
        Assert::IsTrue   (items[1].file.empty(), L"a free block is in no file");
    }


    TEST_METHOD (BuildItems_ABlockPastTheOtherImagesEndIsOnlyInThisOne)
    {
        static constexpr uint32_t  kShortBlocks = 1550;
        static constexpr uint32_t  kPast        = 1560;

        FakeDiskFileIo                io;
        BlockInspectorModel           model;
        vector<Byte>                  volume = MakeProDos();
        vector<Byte>                  other;
        vector<BlockDifferenceItem>   items;



        volume[kPast * kBlockBytes] = 0x77;
        other.assign (volume.begin(), volume.begin() + (ptrdiff_t) (kShortBlocks * kBlockBytes));

        Compare (io, volume, other, model);
        items = BlockDifferenceText::BuildItems (model);

        Assert::AreEqual ((size_t) 1, items.size());
        Assert::AreEqual (kPast, items[0].block);
        Assert::AreEqual (std::wstring (L"Only in a.po"), items[0].kind);
        Assert::AreEqual (0, model.GetDifferences()[0].onlyIn);
    }


    TEST_METHOD (CountKinds_AndFormatKind)
    {
        vector<BlockDifferenceItem>             items = { MakeItem (5, L"", L"Volume bitmap"), MakeItem (6, L"", L"Volume bitmap"), MakeItem (2, L"", L"Directory") };
        vector<std::pair<std::wstring, int>>    kinds = BlockDifferenceText::CountKinds (items);



        Assert::AreEqual ((size_t) 2, kinds.size());
        Assert::AreEqual (std::wstring (L"Directory"), kinds[0].first);
        Assert::AreEqual (1, kinds[0].second);
        Assert::AreEqual (2, kinds[1].second);
        Assert::AreEqual (std::wstring (L"2 volume bitmap"), BlockDifferenceText::FormatKind (kinds[1].first, kinds[1].second));
    }


    TEST_METHOD (BuildRows_FiltersByKindAndSortsByAnyColumn)
    {
        vector<BlockDifferenceItem>  items = { MakeItem (9, L"B", L"File data"), MakeItem (3, L"C", L"Directory"), MakeItem (5, L"A", L"File data") };
        vector<TableRow>             rows;



        rows = BlockDifferenceText::BuildRows (items, {}, -1, false);

        Assert::AreEqual ((size_t) 3, rows.size());
        Assert::AreEqual (std::wstring (L"3"), rows[0].cells[BlockDifferenceText::kBlock], L"block order by default");
        Assert::AreEqual (1, rows[0].finding);

        rows = BlockDifferenceText::BuildRows (items, {}, BlockDifferenceText::kFile, false);

        Assert::AreEqual (std::wstring (L"A"), rows[0].cells[BlockDifferenceText::kFile]);

        rows = BlockDifferenceText::BuildRows (items, {}, BlockDifferenceText::kFile, true);

        Assert::AreEqual (std::wstring (L"C"), rows[0].cells[BlockDifferenceText::kFile], L"a second click reverses the sort");

        rows = BlockDifferenceText::BuildRows (items, { L"File data" }, -1, false);

        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::AreEqual (std::wstring (L"Directory"), rows[0].cells[BlockDifferenceText::kKind]);
    }
};
