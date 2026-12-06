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

    static inline const SideNames  s_kNames = { L"before.po", L"after.po" };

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
        Assert::AreEqual ((size_t) 2, model.GetDifferences().size(), L"the differences include the ones in dates");

        model.SetIgnoringDates (false);

        Assert::AreEqual ((size_t) 2, model.CountDifferent());
    }


    //  A changed file's row, then its block that differs; the free block
    //  that differs is under the Free space row.
    TEST_METHOD (BuildItems_AChangedFileHasItsPathAndTheBlockThatDiffers)
    {
        FakeDiskFileIo               io;
        BlockInspectorModel          model;
        vector<Byte>                 volume  = MakeProDos();
        vector<Byte>                 other   = volume;
        uint32_t                     seed    = 0;
        vector<BlockDifferenceItem>  items;
        bool                         isFound = false;



        Compare (io, volume, volume, model);

        for (uint32_t block = 0; block < k800KBlocks && seed == 0; block++)
        {
            seed = model.GetOwners (block).find (L"SEED") != std::wstring::npos ? block : 0;
        }

        Assert::IsTrue (seed > 0, L"SEED has a block");

        other[seed * kBlockBytes + 0x40] ^= 0xFF;
        other[seed * kBlockBytes + 0x41] ^= 0xFF;

        Compare (io, volume, other, model);
        items = BlockDifferenceText::BuildItems (model.GetVolumeDifferences(), {}, s_kNames);

        for (size_t i = 0; i < items.size(); i++)
        {
            if (items[i].type == BlockDifferenceItem::Type::Row && items[i].cells[BlockDifferenceText::kName].find (L"SEED") != std::wstring::npos)
            {
                isFound = true;

                Assert::IsTrue   (items[i].kind == VolumeDifferenceKind::Changed);
                Assert::AreEqual (std::wstring (L"Contents"), items[i].cells[BlockDifferenceText::kDetails]);
                Assert::IsFalse  (items[i].children.empty());
                Assert::AreEqual (std::wstring (L"2 bytes differ, first at +$040"), items[(size_t) items[i].children[0]].cells[BlockDifferenceText::kDetails]);
                Assert::AreEqual (seed, items[(size_t) items[i].children[0]].blockA, L"the block row selects the block in A");
            }
        }

        Assert::IsTrue (isFound, L"SEED is a changed file");
    }


    TEST_METHOD (Compare_ABlockPastTheOtherImagesEndIsOnlyInThisOne)
    {
        static constexpr uint32_t  kShortBlocks = 1550;
        static constexpr uint32_t  kPast        = 1560;

        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        vector<Byte>         volume = MakeProDos();
        vector<Byte>         other;



        volume[kPast * kBlockBytes] = 0x77;
        other.assign (volume.begin(), volume.begin() + (ptrdiff_t) (kShortBlocks * kBlockBytes));

        Compare (io, volume, other, model);

        Assert::AreEqual ((size_t) 1, model.GetDifferences().size());
        Assert::AreEqual (kPast, model.GetDifferences()[0].block);
        Assert::AreEqual (0, model.GetDifferences()[0].onlyIn);
    }


    //  One volume's rows of each kind, built here rather than compared.
    static vector<VolumeDifferences> MakeVolumes()
    {
        vector<VolumeDifferences>  volumes (1);
        DifferenceRow              changed;
        DifferenceRow              onlyA;
        DifferenceRow              onlyB;
        DifferenceRow              header;
        BlockPairDifference        pair;
        FieldDifference            field;



        volumes[0].firstA = 100;
        volumes[0].firstB = 200;

        pair.number                = 2;
        pair.blockA                = 7;
        pair.blockB                = 9;
        pair.difference.byteCount  = 1;
        pair.difference.firstByte  = 0x10;

        field.label = L"EOF";
        field.a     = L"300";
        field.b     = L"301";

        changed.kind       = VolumeDifferenceKind::Changed;
        changed.path       = L"GAMES/HELLO";
        changed.isContents = true;
        changed.isEntry    = true;
        changed.fields     = { field };
        changed.blocks     = { pair };
        changed.blocksA    = { 5, 7 };
        changed.blocksB    = { 6, 9 };

        onlyA.kind    = VolumeDifferenceKind::OnlyInA;
        onlyA.path    = L"OLD";
        onlyA.blocksA = { 11 };

        onlyB.kind    = VolumeDifferenceKind::OnlyInB;
        onlyB.path    = L"NEW";
        onlyB.blocksB = { 12 };

        header.kind   = VolumeDifferenceKind::Volume;
        header.part   = VolumePart::Header;
        header.fields = { field };

        volumes[0].rows = { changed, onlyA, onlyB, header };

        return volumes;
    }


    TEST_METHOD (BuildItems_EachKindsRowsFieldsAndBlocks)
    {
        vector<VolumeDifferences>    volumes = MakeVolumes();
        vector<BlockDifferenceItem>  items   = BlockDifferenceText::BuildItems (volumes, {}, s_kNames);



        Assert::AreEqual ((size_t) 7, items.size(), L"four rows, the changed file's field and block, and the header's field");

        Assert::AreEqual (std::wstring (L"GAMES/HELLO"), items[0].cells[BlockDifferenceText::kName]);
        Assert::AreEqual (std::wstring (L"Contents and entry"), items[0].cells[BlockDifferenceText::kDetails]);
        Assert::AreEqual (105u, items[0].blockA, L"a row selects its first block, in the image's numbers");
        Assert::AreEqual (206u, items[0].blockB);

        Assert::IsTrue   (items[1].type == BlockDifferenceItem::Type::Field);
        Assert::AreEqual (std::wstring (L"EOF"), items[1].cells[BlockDifferenceText::kName]);
        Assert::AreEqual (std::wstring (L"300"), items[1].cells[BlockDifferenceText::kA]);
        Assert::AreEqual (std::wstring (L"301"), items[1].cells[BlockDifferenceText::kB]);

        Assert::IsTrue   (items[2].type == BlockDifferenceItem::Type::Block);
        Assert::AreEqual (std::wstring (L"Block 2"), items[2].cells[BlockDifferenceText::kName]);
        Assert::AreEqual (std::wstring (L"1 byte differs, at +$010"), items[2].cells[BlockDifferenceText::kDetails]);
        Assert::AreEqual (107u, items[2].blockA);
        Assert::AreEqual (209u, items[2].blockB, L"B's block at B's number");

        Assert::AreEqual (std::wstring (L"Only in before.po"), items[3].cells[BlockDifferenceText::kDetails]);
        Assert::AreEqual (BlockDifferenceItem::kNoBlock, items[4].blockA, L"a row only in B has no block in A");
        Assert::AreEqual (212u, items[4].blockB);
        Assert::AreEqual (std::wstring (L"Header"), items[5].cells[BlockDifferenceText::kName]);

        Assert::IsTrue (BlockDifferenceText::GetSteps (items) == vector<int> { 1, 2, 6 }, L"the fields and the blocks, in list order");
    }


    TEST_METHOD (BuildItems_AHiddenKindHasNoRows)
    {
        vector<BlockDifferenceItem>  items = BlockDifferenceText::BuildItems (MakeVolumes(), { VolumeDifferenceKind::Changed, VolumeDifferenceKind::Volume }, s_kNames);



        Assert::AreEqual ((size_t) 2, items.size());
        Assert::AreEqual (std::wstring (L"OLD"), items[0].cells[BlockDifferenceText::kName]);
        Assert::IsTrue   (BlockDifferenceText::GetSteps (items).empty(), L"no fields or blocks to step through");
    }


    TEST_METHOD (ExpandAllBut_OpensEveryRowWithChildrenAtFirst)
    {
        vector<BlockDifferenceItem>  items = BlockDifferenceText::BuildItems (MakeVolumes(), {}, s_kNames);
        size_t                       open  = 0;



        BlockDifferenceText::ExpandAllBut ({}, items);

        for (const BlockDifferenceItem & item : items)
        {
            Assert::AreEqual (!item.children.empty(), item.isExpanded, item.key.c_str());
            open += item.isExpanded ? 1 : 0;
        }

        Assert::IsTrue (open > 0, L"the tree has rows with children");
    }


    TEST_METHOD (Refilter_KeepsTheClosedRowsAndTheSelectionByKey)
    {
        vector<BlockDifferenceItem>  all      = BlockDifferenceText::BuildItems (MakeVolumes(), {}, s_kNames);
        int                          header   = BlockDifferenceText::FindKey (all, all[5].key);
        std::wstring                 selected = all[6].key;
        vector<BlockDifferenceItem>  fewer;
        vector<BlockDifferenceItem>  again;
        std::set<std::wstring>       kept;



        BlockDifferenceText::ExpandAllBut ({}, all);

        all[(size_t) header].isExpanded = false;
        all[0].isExpanded               = false;

        fewer = BlockDifferenceText::BuildItems (MakeVolumes(), { VolumeDifferenceKind::Changed }, s_kNames);
        kept = BlockDifferenceText::GetCollapsedKeys ({}, all);
        BlockDifferenceText::ExpandAllBut (kept, fewer);

        Assert::AreEqual (5, header);
        Assert::AreNotEqual (all[3].key, all[4].key, L"the rows' keys differ");
        Assert::AreEqual (std::wstring (L"Header"), fewer[(size_t) BlockDifferenceText::FindKey (fewer, all[5].key)].cells[BlockDifferenceText::kName]);
        Assert::IsFalse  (fewer[(size_t) BlockDifferenceText::FindKey (fewer, all[5].key)].isExpanded, L"the header stays closed with the changed rows hidden");
        Assert::AreEqual (3, BlockDifferenceText::FindKey (fewer, selected), L"the selected field is found again");

        again = BlockDifferenceText::BuildItems (MakeVolumes(), {}, s_kNames);
        BlockDifferenceText::ExpandAllBut (BlockDifferenceText::GetCollapsedKeys (kept, fewer), again);

        Assert::IsFalse  (again[5].isExpanded, L"and when the changed rows come back");
        Assert::IsFalse  (again[0].isExpanded, L"a row the filter hid is closed again when it is listed again");
        Assert::AreEqual (-1, BlockDifferenceText::FindKey (again, L"no such row"));
    }


    TEST_METHOD (CountsPillsTotalsAndPosition)
    {
        vector<BlockDifferenceText::KindCount>  counts = BlockDifferenceText::CountKinds (MakeVolumes());



        Assert::AreEqual ((size_t) 4, counts.size());
        Assert::IsTrue   (counts[0].first == VolumeDifferenceKind::Changed);
        Assert::AreEqual (1, counts[0].second);
        Assert::AreEqual (std::wstring (L"1 only in after.po"), BlockDifferenceText::FormatKind (VolumeDifferenceKind::OnlyInB, 1, s_kNames));
        Assert::AreEqual (std::wstring (L"1 changed, 1 only in before.po, 1 only in after.po, 1 volume structure"), BlockDifferenceText::FormatTotals (counts, s_kNames));
        Assert::AreEqual (std::wstring (L"Only in after.po (1)"),     BlockDifferenceText::FormatPill (VolumeDifferenceKind::OnlyInB, 1, s_kNames));
        Assert::AreEqual (std::wstring (L"Volume structure (12)"),    BlockDifferenceText::FormatPill (VolumeDifferenceKind::Volume, 12, s_kNames));
        Assert::AreEqual (std::wstring (L"The images are identical"), BlockDifferenceText::FormatTotals ({}, s_kNames));
        Assert::AreEqual (std::wstring (L"2 of 5 differences"), BlockDifferenceText::FormatPosition (1, 5));
        Assert::AreEqual (std::wstring (L"5 differences"), BlockDifferenceText::FormatPosition (-1, 5));
    }


    TEST_METHOD (DescribeBlock_GivesWhyEachImagesBlockDiffers)
    {
        vector<VolumeDifferences>  volumes (1);
        DifferenceRow              bitmap;
        DifferenceRow              run;
        DifferenceRow              file;
        VolumeDifferenceKind       kind = VolumeDifferenceKind::FreeSpace;



        run.kind    = VolumeDifferenceKind::Volume;
        run.usedIn  = 1;
        run.blocksA = { 128, 129 };
        run.blocksB = { 128, 129 };

        bitmap.kind     = VolumeDifferenceKind::Volume;
        bitmap.part     = VolumePart::Bitmap;
        bitmap.children = { run };

        file.kind       = VolumeDifferenceKind::Changed;
        file.path       = L"SEED";
        file.isContents = true;
        file.blocksA    = { 300 };
        file.blocksB    = { 310 };

        volumes[0].firstA = 0;
        volumes[0].firstB = 0;
        volumes[0].rows   = { bitmap, file };

        Assert::AreEqual (std::wstring (L"Marked as used but not part of any file"), BlockDifferenceText::DescribeBlock (volumes, 129, true, s_kNames, kind));
        Assert::IsTrue   (kind == VolumeDifferenceKind::Volume);
        Assert::AreEqual (std::wstring (L"Free here, marked as used in after.po but not part of any file"), BlockDifferenceText::DescribeBlock (volumes, 128, false, s_kNames, kind));
        Assert::AreEqual (std::wstring (L"SEED: contents differ"), BlockDifferenceText::DescribeBlock (volumes, 300, false, s_kNames, kind));
        Assert::AreEqual (std::wstring (L"SEED: contents differ"), BlockDifferenceText::DescribeBlock (volumes, 310, true, s_kNames, kind));
        Assert::AreEqual (std::wstring(), BlockDifferenceText::DescribeBlock (volumes, 310, false, s_kNames, kind), L"a file's blocks are each image's");
    }


    TEST_METHOD (FormatSummary_IsASentenceOfEachKind)
    {
        vector<VolumeDifferences>  volumes = MakeVolumes();
        DifferenceRow              bitmap;



        bitmap.kind = VolumeDifferenceKind::Volume;
        bitmap.part = VolumePart::Bitmap;
        volumes[0].rows.push_back (bitmap);

        Assert::AreEqual (std::wstring (L"5 differences: 1 file changed, 1 only in before.po, 1 only in after.po, 2 in the volume's structures (the header, the bitmap)"),
                          BlockDifferenceText::FormatSummary (volumes, s_kNames));
        Assert::AreEqual (std::wstring (L"The images are identical"), BlockDifferenceText::FormatSummary ({}, s_kNames));
        Assert::IsTrue   (BlockDifferenceText::GetMethodTip().starts_with (L"Files are matched by path"));
    }


    TEST_METHOD (BuildItems_ABitmapRunIsOneRowWithItsOwner)
    {
        vector<VolumeDifferences>    volumes (1);
        DifferenceRow                bitmap;
        DifferenceRow                used;
        DifferenceRow                marked;
        vector<BlockDifferenceItem>  items;



        used.kind    = VolumeDifferenceKind::Volume;
        used.usedIn  = 1;
        used.owner   = L"SAVES/GAME.DAT";
        used.blocksA = { 128, 129, 130 };
        used.blocksB = used.blocksA;

        marked         = used;
        marked.usedIn  = 0;
        marked.owner   = std::wstring();
        marked.blocksA = { 140 };
        marked.blocksB = marked.blocksA;

        bitmap.kind     = VolumeDifferenceKind::Volume;
        bitmap.part     = VolumePart::Bitmap;
        bitmap.children = { used, marked };

        volumes[0].firstA = 1000;
        volumes[0].firstB = 2000;
        volumes[0].rows   = { bitmap };

        items = BlockDifferenceText::BuildItems (volumes, {}, s_kNames);

        Assert::AreEqual ((size_t) 3, items.size());
        Assert::AreEqual (std::wstring (L"Blocks 128-130"), items[1].cells[BlockDifferenceText::kName]);
        Assert::AreEqual (std::wstring (L"Used by SAVES/GAME.DAT in after.po, free in before.po"), items[1].cells[BlockDifferenceText::kDetails]);
        Assert::IsTrue   ((vector<uint32_t> { 1128, 1129, 1130 }) == items[1].runA, L"the run's blocks in A's numbers");
        Assert::AreEqual (std::wstring (L"Block 140"), items[2].cells[BlockDifferenceText::kName]);
        Assert::AreEqual (std::wstring (L"Marked used, no file uses it, in before.po"), items[2].cells[BlockDifferenceText::kDetails]);
        Assert::IsTrue   (BlockDifferenceText::GetSteps (items) == vector<int> { 1, 2 }, L"each run is one step");
    }


    TEST_METHOD (BuildItems_ARunComparedByPositionIsOneStep)
    {
        vector<VolumeDifferences>    volumes (1);
        DifferenceRow                run;
        vector<BlockDifferenceItem>  items;



        for (uint32_t block : { 7u, 8u, 9u })
        {
            BlockPairDifference  pair;

            pair.number = block;
            pair.blockA = block;
            pair.blockB = block;

            run.blocks.push_back  (pair);
            run.blocksA.push_back (block);
            run.blocksB.push_back (block);
        }

        volumes[0].isByPosition = true;
        volumes[0].rows         = { run };

        items = BlockDifferenceText::BuildItems (volumes, {}, s_kNames);

        Assert::AreEqual ((size_t) 1, items.size(), L"no row for each block");
        Assert::AreEqual (std::wstring (L"Blocks 7-9"), items[0].cells[BlockDifferenceText::kName]);
        Assert::AreEqual (std::wstring (L"3 blocks differ"), items[0].cells[BlockDifferenceText::kDetails]);
        Assert::IsTrue   (BlockDifferenceText::GetSteps (items) == vector<int> { 0 });
        Assert::AreEqual ((size_t) 3, items[0].runA.size());
    }
};
