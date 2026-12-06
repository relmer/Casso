#include "Pch.h"
#include "../EhmTestHelper.h"
#include "BlockVolumeBuilder.h"
#include "FakeDiskFileIo.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorWorker.h"
#include "Devices/Disk/Inspector/Blocks/FileBlockList.h"
#include "Devices/Disk/Inspector/Blocks/VolumeComparison.h"
#include "Devices/Disk/MemoryBlockStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeComparisonTests
//
//  Two volumes built in memory compared by file, for ProDOS, Pascal and HFS
//  where each case exists: the rows for changed files, files in one image,
//  entries, dates and locations, forks, the bitmap and the free space; an
//  unrecognized volume compared by position; a card's partitions through
//  the model; a canceled comparison; and the blocks read.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (VolumeComparisonTests)
{
public:

    static constexpr size_t    kBlockBytes  = BlockVolumeBuilder::kBlockBytes;
    static constexpr uint32_t  kExtendedKey = 1500;
    static constexpr size_t    kForkBytes   = 1200;
    static constexpr Byte      kForkSeed    = 0x60;
    static constexpr int64_t   kTime        = 1'700'000'000;

    static constexpr TestFileSystem  kAll[]  = { TestFileSystem::ProDos, TestFileSystem::Pascal, TestFileSystem::Hfs };
    static constexpr TestFileSystem  kMaps[] = { TestFileSystem::ProDos, TestFileSystem::Hfs };

    //  An IBlockStore over bytes in memory that counts the reads of each
    //  block.
    class CountingStore : public IBlockStore
    {
    public:
        explicit CountingStore (const vector<Byte> & bytes) : m_bytes (bytes) {}

        uint32_t  GetBlockCount() const override { return (uint32_t) (m_bytes.size() / kBlockBytes); }
        HRESULT   Commit() override { return S_OK; }

        HRESULT  WriteBlocks (uint32_t, std::span<const Byte>) override { return E_NOTIMPL; }

        HRESULT  ReadBlocks (uint32_t first, uint32_t count, std::span<Byte> outBytes) override
        {
            for (uint32_t i = 0; i < count; i++)
            {
                reads[first + i]++;
            }

            std::copy_n (m_bytes.begin() + (ptrdiff_t) first * kBlockBytes, (size_t) count * kBlockBytes, outBytes.begin());

            return S_OK;
        }

        std::map<uint32_t, int>  reads;

    private:
        const vector<Byte>  & m_bytes;
    };


    static LPCWSTR GetName (TestFileSystem fileSystem)
    {
        return fileSystem == TestFileSystem::ProDos ? L"ProDOS" : fileSystem == TestFileSystem::Pascal ? L"Pascal" : L"HFS";
    }


    static VolumeDifferences Compare (const vector<Byte> & a, const vector<Byte> & b, const VolumeComparisonOptions & options = {})
    {
        BlockMap           mapA   = BlockVolumeBuilder::Map (a);
        BlockMap           mapB   = BlockVolumeBuilder::Map (b);
        MemoryBlockStore   storeA (a);
        MemoryBlockStore   storeB (b);
        VolumeComparison   comparison ({ mapA, storeA }, { mapB, storeB });
        VolumeDifferences  all;



        AssertSucceeded (comparison.Compare (all));

        return VolumeComparison::Filter (all, options);
    }


    static const DifferenceRow * FindRow (const VolumeDifferences & differences, VolumeDifferenceKind kind, const std::wstring & path)
    {
        for (const DifferenceRow & row : differences.rows)
        {
            if (row.kind == kind && row.path == path)
            {
                return &row;
            }
        }

        return nullptr;
    }


    static const DifferenceRow * FindPart (const VolumeDifferences & differences, VolumePart part)
    {
        for (const DifferenceRow & row : differences.rows)
        {
            if (row.kind == VolumeDifferenceKind::Volume && row.part == part)
            {
                return &row;
            }
        }

        return nullptr;
    }


    static bool HasField (const DifferenceRow & row, const std::wstring & label)
    {
        return std::any_of (row.fields.begin(), row.fields.end(), [&label] (const FieldDifference & field) { return field.label == label; });
    }


    //  A file's block in an image, by its fork and its number in the fork.
    static uint32_t GetDataBlock (const vector<Byte> & image, const std::wstring & path, size_t fork, size_t number)
    {
        BlockMap  map = BlockVolumeBuilder::Map (image);



        return FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, path)).GetFork (fork).blocks[number];
    }


    //  A block free in the volume, near its end.
    static uint32_t FindFreeBlock (const vector<Byte> & image)
    {
        constexpr uint32_t  kFromEnd = 8;

        BlockMap  map   = BlockVolumeBuilder::Map (image);
        uint32_t  block = map.GetBlockCount() - kFromEnd;



        while (block > 0 && map.blocks[block].role != SectorRole::Free)
        {
            block--;
        }

        Assert::IsTrue (block > 0, L"the volume has a free block");

        return block;
    }


    TEST_METHOD (EqualVolumes_HaveNoRows)
    {
        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>  image = BlockVolumeBuilder::Make (fileSystem);



            Assert::IsTrue (Compare (image, image).rows.empty(), GetName (fileSystem));
        }
    }


    TEST_METHOD (AChangedByte_IsAChangedFilesBlock)
    {
        constexpr size_t  kNumber = 2;
        constexpr size_t  kOffset = 5;

        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>            a     = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>            b     = a;
            uint32_t                block = GetDataBlock (a, L"BETA", 0, kNumber);
            VolumeDifferences       diffs;
            const DifferenceRow   * row   = nullptr;



            b[block * kBlockBytes + kOffset] ^= 0xFF;

            diffs = Compare (a, b);
            row   = FindRow (diffs, VolumeDifferenceKind::Changed, L"BETA");

            Assert::AreEqual ((size_t) 1, diffs.rows.size(), GetName (fileSystem));
            Assert::IsNotNull (row, GetName (fileSystem));
            Assert::IsTrue    (row->isContents);
            Assert::IsFalse   (row->isEntry);
            Assert::AreEqual  ((size_t) 1, row->blocks.size());
            Assert::AreEqual  ((uint32_t) kNumber, row->blocks[0].number);
            Assert::AreEqual  (block, row->blocks[0].blockA);
            Assert::AreEqual  (block, row->blocks[0].blockB);
            Assert::AreEqual  ((uint32_t) kOffset, row->blocks[0].difference.firstByte);
            Assert::AreEqual  (1u, row->blocks[0].difference.byteCount);
            Assert::IsFalse   (row->blocksA.empty(), L"the row covers the file's blocks");
        }
    }


    TEST_METHOD (AFileInOneImage_IsOnlyInThatImage)
    {
        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>       a     = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>       b     = BlockVolumeBuilder::Make (fileSystem, { .hasGamma = true });
            VolumeDifferences  diffs = Compare (a, b);



            Assert::IsNotNull (FindRow (diffs, VolumeDifferenceKind::OnlyInB, L"GAMMA"), GetName (fileSystem));
            Assert::IsFalse   (FindRow (diffs, VolumeDifferenceKind::OnlyInB, L"GAMMA")->blocksB.empty());
            Assert::IsNull    (FindRow (diffs, VolumeDifferenceKind::Changed, L"ALPHA"), GetName (fileSystem));
            Assert::IsNull    (FindRow (diffs, VolumeDifferenceKind::Changed, L"BETA"), GetName (fileSystem));

            diffs = Compare (b, a);

            Assert::IsNotNull (FindRow (diffs, VolumeDifferenceKind::OnlyInA, L"GAMMA"), GetName (fileSystem));
        }
    }


    TEST_METHOD (ALongerFile_DiffersFromTheShortersEof)
    {
        constexpr size_t  kLonger = 3300;

        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>            a     = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>            b     = BlockVolumeBuilder::Make (fileSystem, { .betaBytes = kLonger });
            size_t                  eof   = TestVolumeSpec().betaBytes;
            VolumeDifferences       diffs = Compare (a, b);
            const DifferenceRow   * row   = FindRow (diffs, VolumeDifferenceKind::Changed, L"BETA");



            Assert::IsNotNull (row, GetName (fileSystem));
            Assert::IsTrue    (row->isContents);
            Assert::IsTrue    (HasField (*row, L"EOF"), GetName (fileSystem));
            Assert::AreEqual  ((size_t) 2, row->blocks.size(), GetName (fileSystem));
            Assert::AreEqual  ((uint32_t) (eof / kBlockBytes), row->blocks[0].number);
            Assert::AreEqual  ((uint32_t) (eof % kBlockBytes), row->blocks[0].difference.firstByte, L"from A's EOF");
            Assert::AreEqual  ((uint32_t) (kBlockBytes - eof % kBlockBytes), row->blocks[0].difference.byteCount);
            Assert::AreEqual  (BlockPairDifference::kNoBlock, row->blocks[1].blockA, L"past A's last block");
        }
    }


    TEST_METHOD (AnEntryOnlyChange_IsTheEntrysFields)
    {
        static constexpr LPCWSTR  kFields[] = { L"Aux type", L"Type", L"Finder information" };

        for (size_t i = 0; i < std::size (kAll); i++)
        {
            vector<Byte>            a     = BlockVolumeBuilder::Make (kAll[i]);
            vector<Byte>            b     = BlockVolumeBuilder::Make (kAll[i], { .isAlternate = true });
            VolumeDifferences       diffs = Compare (a, b);
            const DifferenceRow   * row   = FindRow (diffs, VolumeDifferenceKind::Changed, L"ALPHA");



            Assert::IsNotNull (row, GetName (kAll[i]));
            Assert::IsTrue    (row->isEntry);
            Assert::IsFalse   (row->isContents);
            Assert::IsTrue    (HasField (*row, kFields[i]), GetName (kAll[i]));
        }
    }


    TEST_METHOD (ADateOnlyChange_IsListedOnlyWithDates)
    {
        constexpr Word    kOtherDate  = 0x5B42;
        constexpr size_t  kModifiedAt = 48;
        constexpr size_t  kFinderAt   = 4;

        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>            a      = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>            b      = BlockVolumeBuilder::Make (fileSystem, { .alphaDate = kOtherDate });
            size_t                  record = 0;
            VolumeDifferences       diffs;
            const DifferenceRow   * row    = nullptr;



            if (fileSystem == TestFileSystem::Hfs)
            {
                b      = a;
                record = BlockVolumeBuilder::FindBytes (b, BlockVolumeBuilder::kAlphaFinder) - kFinderAt;

                b[record + kModifiedAt + 3] ^= 0x01;
            }

            Assert::IsNull (FindRow (Compare (a, b), VolumeDifferenceKind::Changed, L"ALPHA"), GetName (fileSystem));

            diffs = Compare (a, b, { .isComparingDates = true });
            row   = FindRow (diffs, VolumeDifferenceKind::Changed, L"ALPHA");

            Assert::IsNotNull (row, GetName (fileSystem));
            Assert::IsTrue    (row->isEntry);
            Assert::IsFalse   (row->isContents);
            Assert::IsTrue    (std::all_of (row->fields.begin(), row->fields.end(), [] (const FieldDifference & field) { return field.isDate; }));
        }
    }


    TEST_METHOD (TheSameFilesAtOtherBlocks_DifferOnlyWithLocation)
    {
        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>            a     = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>            b     = BlockVolumeBuilder::Make (fileSystem, { .isReversed = true });
            VolumeDifferences       diffs = Compare (a, b);
            const DifferenceRow   * row   = nullptr;



            Assert::IsNull (FindRow (diffs, VolumeDifferenceKind::Changed, L"ALPHA"), GetName (fileSystem));
            Assert::IsNull (FindRow (diffs, VolumeDifferenceKind::Changed, L"BETA"), GetName (fileSystem));

            diffs = Compare (a, b, { .isComparingLocation = true });
            row   = FindRow (diffs, VolumeDifferenceKind::Changed, L"ALPHA");

            Assert::IsNotNull (row, GetName (fileSystem));
            Assert::IsFalse   (row->isContents);
            Assert::IsTrue    (std::any_of (row->fields.begin(), row->fields.end(), [] (const FieldDifference & field) { return field.isLocation; }));
        }
    }


    TEST_METHOD (ProDos_ASparseBlockMatchesABlockOfZeros)
    {
        constexpr size_t  kSapBytes = 70'000;
        constexpr size_t  kHole     = 3;

        vector<Byte>   a     = BlockVolumeBuilder::Make (TestFileSystem::ProDos);
        vector<Byte>   b;
        BlockMap       map;
        FileBlockList  list;
        uint32_t       index = 0;
        uint32_t       data  = 0;



        BlockVolumeBuilder::WriteProDos (a, "SAP", BlockVolumeBuilder::MakePayload (kSapBytes, BlockVolumeBuilder::kBetaSeed));

        map   = BlockVolumeBuilder::Map (a);
        list  = FileBlockList::Make (map, BlockVolumeBuilder::FindFile (map, L"SAP"));
        index = list.GetFork (0).indexBlocks[0];
        data  = list.GetFork (0).blocks[kHole];
        b     = a;

        a[index * kBlockBytes + kHole]                   = 0;
        a[index * kBlockBytes + kBlockBytes / 2 + kHole] = 0;

        std::fill_n (b.begin() + (ptrdiff_t) (data * kBlockBytes), kBlockBytes, Byte (0));

        Assert::AreEqual (FileFork::kSparse, GetDataBlock (a, L"SAP", 0, kHole));
        Assert::IsNull   (FindRow (Compare (a, b), VolumeDifferenceKind::Changed, L"SAP"));
    }


    TEST_METHOD (AResourceForkChange_IsInTheSecondFork)
    {
        constexpr size_t  kNumber = 1;

        for (TestFileSystem fileSystem : kMaps)
        {
            vector<Byte>            a       = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>            b;
            FilePayload             payload = BlockVolumeBuilder::MakePayload (BlockVolumeBuilder::kAlphaBytes, BlockVolumeBuilder::kAlphaSeed);
            uint32_t                block   = 0;
            VolumeDifferences       diffs;
            const DifferenceRow   * row     = nullptr;



            if (fileSystem == TestFileSystem::ProDos)
            {
                BlockVolumeBuilder::AddExtended (a, "FORKS", kExtendedKey, BlockVolumeBuilder::kAlphaBytes, kForkBytes, kForkSeed);
            }
            else
            {
                payload.resourceFork    = BlockVolumeBuilder::MakePayload (kForkBytes, kForkSeed).bytes;
                payload.hasResourceFork = true;

                AssertSucceeded (HfsWriter::Write (a, FilePath::Parse ("FORKS"), payload));
            }

            b     = a;
            block = GetDataBlock (a, L"FORKS", BlockMapEntry::kResourceFork, kNumber);

            b[block * kBlockBytes] ^= 0xFF;

            diffs = Compare (a, b);
            row   = FindRow (diffs, VolumeDifferenceKind::Changed, L"FORKS");

            Assert::IsNotNull (row, GetName (fileSystem));
            Assert::AreEqual  ((size_t) 1, row->blocks.size());
            Assert::AreEqual  ((size_t) BlockMapEntry::kResourceFork, row->blocks[0].fork);
            Assert::AreEqual  ((uint32_t) kNumber, row->blocks[0].number);
            Assert::AreEqual  (block, row->blocks[0].blockA);
        }
    }


    TEST_METHOD (ABitmapChange_IsTheBlockUsedInOneImage)
    {
        constexpr size_t    kBitmapPointer = 2 * kBlockBytes + 0x27;
        constexpr size_t    kMdb           = 2 * kBlockBytes;
        constexpr size_t    kVbmStart      = 14;
        constexpr size_t    kAllocBlocks   = 18;
        constexpr size_t    kAllocSize     = 20;
        constexpr size_t    kAllocStart    = 28;
        constexpr uint32_t  kFromEnd       = 10;

        for (TestFileSystem fileSystem : kMaps)
        {
            vector<Byte>            a     = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>            b     = a;
            uint32_t                block = 0;
            uint32_t                unit  = 0;
            size_t                  at    = 0;
            VolumeDifferences       diffs;
            const DifferenceRow   * row   = nullptr;



            if (fileSystem == TestFileSystem::ProDos)
            {
                block = FindFreeBlock (a);
                at    = (a[kBitmapPointer] | (a[kBitmapPointer + 1] << 8)) * kBlockBytes + block / 8;

                b[at] &= (Byte) ~(0x80 >> (block % 8));
            }
            else
            {
                unit  = ((a[kMdb + kAllocBlocks] << 8) | a[kMdb + kAllocBlocks + 1]) - kFromEnd;
                block = ((a[kMdb + kAllocStart] << 8) | a[kMdb + kAllocStart + 1])
                      + unit * (((uint32_t) a[kMdb + kAllocSize + 2] << 8 | a[kMdb + kAllocSize + 3]) / (uint32_t) kBlockBytes);
                at    = ((a[kMdb + kVbmStart] << 8) | a[kMdb + kVbmStart + 1]) * kBlockBytes + unit / 8;

                b[at] |= (Byte) (0x80 >> (unit % 8));
            }

            diffs = Compare (a, b);
            row   = FindPart (diffs, VolumePart::Bitmap);

            Assert::IsNotNull (row, GetName (fileSystem));
            Assert::AreEqual  ((size_t) 1, row->children.size(), GetName (fileSystem));
            Assert::AreEqual  (block, row->blocksA[0]);
            Assert::AreEqual  (1, row->children[0].usedIn, L"marked used in B");
            Assert::IsTrue    (row->children[0].owner.empty(), L"no file uses it");
            Assert::AreEqual  (block, row->children[0].blocksA[0]);
        }
    }


    TEST_METHOD (AChangeInFreeSpace_IsARunOfFreeSpace)
    {
        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>            a     = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>            b     = a;
            uint32_t                block = FindFreeBlock (a);
            VolumeDifferences       diffs;
            const DifferenceRow   * row   = nullptr;



            b[block * kBlockBytes] ^= 0xFF;

            diffs = Compare (a, b);

            Assert::AreEqual ((size_t) 1, diffs.rows.size(), GetName (fileSystem));

            row = &diffs.rows[0];

            Assert::IsTrue   (row->kind == VolumeDifferenceKind::FreeSpace, GetName (fileSystem));
            Assert::AreEqual ((size_t) 1, row->children.size());
            Assert::AreEqual (block, row->children[0].blocksA[0]);
        }
    }


    TEST_METHOD (AnUnrecognizedVolume_IsComparedByPosition)
    {
        constexpr size_t    kBlocks = 64;
        constexpr uint32_t  kBlock  = 7;

        vector<Byte>       a (kBlocks * kBlockBytes, 0);
        vector<Byte>       b = a;
        VolumeDifferences  diffs;



        b[kBlock * kBlockBytes + 3] = 1;

        diffs = Compare (a, b);

        Assert::IsTrue   (diffs.isByPosition);
        Assert::AreEqual ((size_t) 1, diffs.rows.size());
        Assert::IsTrue   (diffs.rows[0].path.empty());
        Assert::AreEqual (kBlock, diffs.rows[0].blocks[0].number);
        Assert::AreEqual (kBlock, diffs.rows[0].blocksA[0]);
    }


    TEST_METHOD (SideBySideBlocksComparedByPosition_ShareARow)
    {
        constexpr size_t  kBlocks = 64;

        vector<Byte>       a (kBlocks * kBlockBytes, 0);
        vector<Byte>       b = a;
        VolumeDifferences  diffs;



        for (uint32_t block : { 7u, 8u, 9u, 20u })
        {
            b[block * kBlockBytes] = 1;
        }

        diffs = Compare (a, b);

        Assert::AreEqual ((size_t) 2, diffs.rows.size(), L"blocks 7 to 9, then block 20");
        Assert::AreEqual ((size_t) 3, diffs.rows[0].blocks.size());
        Assert::IsTrue   ((vector<uint32_t> { 7, 8, 9 }) == diffs.rows[0].blocksA);
        Assert::AreEqual (20u, diffs.rows[1].blocksB[0]);
    }


    TEST_METHOD (ProDos_ABlockFreedInTheBitmap_IsUsedByItsFileInTheOtherImage)
    {
        constexpr size_t  kKeyBlock        = 2 * kBlockBytes;
        constexpr size_t  kBitmapPointer   = kKeyBlock + 0x27;
        constexpr size_t  kEntryStart      = 4;
        constexpr size_t  kEntryBytes      = 0x27;
        constexpr size_t  kFirstFileEntry  = 1;
        constexpr size_t  kEntriesPerBlock = 13;

        vector<Byte>            a     = BlockVolumeBuilder::Make (TestFileSystem::ProDos);
        vector<Byte>            b     = a;
        BlockMap                map   = BlockVolumeBuilder::Map (a);
        uint32_t                block = 0;
        size_t                  at    = 0;
        VolumeDifferences       diffs;
        const DifferenceRow   * row   = nullptr;



        while (block < map.GetBlockCount() && (map.blocks[block].owners.empty() || map.blocks[block].role != SectorRole::FileData))
        {
            block++;
        }

        Assert::IsTrue (block < map.GetBlockCount(), L"a file's block");

        //  B is A with the volume directory's first block emptied of files,
        //  and the block free in its bitmap.
        for (size_t entry = kFirstFileEntry; entry < kEntriesPerBlock; entry++)
        {
            b[kKeyBlock + kEntryStart + entry * kEntryBytes] = 0;
        }

        at     = (a[kBitmapPointer] | (a[kBitmapPointer + 1] << 8)) * kBlockBytes + block / 8;
        b[at] |= (Byte) (0x80 >> (block % 8));

        diffs = Compare (a, b);
        row   = FindPart (diffs, VolumePart::Bitmap);

        Assert::IsNotNull (row);
        Assert::AreEqual  ((size_t) 1, row->children.size());
        Assert::AreEqual  (0, row->children[0].usedIn, L"used in A");
        Assert::AreEqual  (map.files[(size_t) map.blocks[block].owners.front()], row->children[0].owner);
    }


    //  A byte past a directory block's entries doesn't change a file, but
    //  the block differs, so it is listed with the volume's structures.
    TEST_METHOD (ProDos_ADirectoryBlocksSlackThatDiffers_IsListed)
    {
        vector<Byte>            a     = BlockVolumeBuilder::Make (TestFileSystem::ProDos);
        vector<Byte>            b     = a;
        BlockMap                map   = BlockVolumeBuilder::Map (a);
        uint32_t                block = 0;
        VolumeDifferences       diffs;
        const DifferenceRow   * row   = nullptr;



        while (block < map.GetBlockCount() && map.blocks[block].role != SectorRole::CatalogOrDirectory)
        {
            block++;
        }

        Assert::IsTrue (block < map.GetBlockCount(), L"a directory block");

        b[block * kBlockBytes + kBlockBytes - 1] ^= 0xFF;

        diffs = Compare (a, b);
        row   = FindPart (diffs, VolumePart::Directory);

        Assert::IsNotNull (row, L"the directory block is listed");
        Assert::IsTrue    (row->kind == VolumeDifferenceKind::Volume);
        Assert::IsTrue    ((vector<uint32_t> { block }) == row->blocksA);
        Assert::AreEqual  ((size_t) 1, row->blocks.size());
    }


    TEST_METHOD (ACanceledComparison_EndsWithAbort)
    {
        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>       image  = BlockVolumeBuilder::Make (fileSystem);
            BlockMap           map    = BlockVolumeBuilder::Map (image);
            MemoryBlockStore   store  (image);
            BlockJobProgress   progress;
            VolumeComparison   comparison ({ map, store }, { map, store }, &progress);
            VolumeDifferences  diffs;



            progress.isCanceled = true;

            Assert::AreEqual (E_ABORT, comparison.Compare (diffs), GetName (fileSystem));
        }
    }


    TEST_METHOD (TheSameLayout_ReadsNoFileBlockASecondTime)
    {
        for (TestFileSystem fileSystem : kAll)
        {
            vector<Byte>       a       = BlockVolumeBuilder::Make (fileSystem);
            vector<Byte>       b       = a;
            uint32_t           changed = GetDataBlock (a, L"ALPHA", 0, 0);
            BlockMap           mapA    = BlockVolumeBuilder::Map (a);
            BlockMap           mapB    = BlockVolumeBuilder::Map (b);
            CountingStore      storeA  (a);
            CountingStore      storeB  (b);
            VolumeComparison   comparison ({ mapA, storeA }, { mapB, storeB });
            VolumeDifferences  diffs;



            b[changed * kBlockBytes] ^= 0xFF;

            AssertSucceeded (comparison.Compare (diffs));

            for (uint32_t block : FileBlockList::Make (mapA, BlockVolumeBuilder::FindFile (mapA, L"BETA")).GetBlocks())
            {
                Assert::AreEqual (1, storeA.reads[block], GetName (fileSystem));
                Assert::AreEqual (1, storeB.reads[block], GetName (fileSystem));
            }

            Assert::AreEqual (2, storeA.reads[changed], L"a block that differs is read again");
        }
    }


    static void PutLong (vector<Byte> & disk, size_t at, uint32_t value)
    {
        disk[at]     = (Byte) (value >> 24);
        disk[at + 1] = (Byte) (value >> 16);
        disk[at + 2] = (Byte) (value >> 8);
        disk[at + 3] = (Byte) value;
    }


    static void PutText (vector<Byte> & disk, size_t at, LPCSTR text)
    {
        std::copy (text, text + strlen (text), disk.begin() + (ptrdiff_t) at);
    }


    //  An Apple Partition Map with two ProDOS partitions.
    static vector<Byte> MakeCard (const vector<Byte> & first, const vector<Byte> & second)
    {
        constexpr uint32_t  kStart   = 64;
        constexpr uint32_t  kSize    = (uint32_t) BlockVolumeBuilder::k800KBlocks;
        constexpr uint32_t  kEntries = 3;

        vector<Byte>  disk ((size_t) (kStart + 2 * kSize) * kBlockBytes, 0);



        disk[0] = 'E';
        disk[1] = 'R';
        disk[2] = 0x02;
        PutLong (disk, 4, kStart + 2 * kSize);

        for (uint32_t entry = 1; entry <= kEntries; entry++)
        {
            disk[entry * kBlockBytes]     = 'P';
            disk[entry * kBlockBytes + 1] = 'M';
            PutLong (disk, entry * kBlockBytes + 4, kEntries);
        }

        PutLong (disk, kBlockBytes + 8, 1);
        PutLong (disk, kBlockBytes + 12, kStart - 1);
        PutText (disk, kBlockBytes + 48, "Apple_partition_map");

        for (uint32_t i = 0; i < 2; i++)
        {
            PutLong (disk, (2 + i) * kBlockBytes + 8, kStart + i * kSize);
            PutLong (disk, (2 + i) * kBlockBytes + 12, kSize);
            PutText (disk, (2 + i) * kBlockBytes + 16, i == 0 ? "One" : "Two");
            PutText (disk, (2 + i) * kBlockBytes + 48, "Apple_PRODOS");
        }

        std::copy (first.begin(), first.end(), disk.begin() + (ptrdiff_t) kStart * kBlockBytes);
        std::copy (second.begin(), second.end(), disk.begin() + (ptrdiff_t) (kStart + kSize) * kBlockBytes);

        return disk;
    }


    TEST_METHOD (ACard_ComparesEachPartitionWithTheOneAtItsPosition)
    {
        constexpr uint32_t  kSecond = 64 + (uint32_t) BlockVolumeBuilder::k800KBlocks;

        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        vector<Byte>                     volume  = BlockVolumeBuilder::Make (TestFileSystem::ProDos);
        vector<Byte>                     changed = volume;
        vector<Byte>                     a;
        vector<Byte>                     b;
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        changed[GetDataBlock (volume, L"BETA", 0, 1) * kBlockBytes] ^= 0xFF;

        a = MakeCard (volume, volume);
        b = MakeCard (volume, changed);

        io.files["a.hd"]  = a;
        io.stamps["a.hd"] = { a.size(), kTime };
        io.files["b.hd"]  = b;
        io.stamps["b.hd"] = { b.size(), kTime };

        AssertSucceeded (BlockImageFile::Open (io, "a.hd", file, error));
        AssertSucceeded (model.Open (std::move (file)));
        AssertSucceeded (BlockImageFile::Open (io, "b.hd", file, error));
        AssertSucceeded (model.CompareWith (std::move (file)));

        Assert::AreEqual (2, model.GetVolumeCount());
        Assert::AreEqual (2, model.GetOtherVolumeCount());
        Assert::IsTrue   (model.GetOtherVolumeMap (1).fileSystem == BlockFileSystem::ProDos);
        Assert::AreEqual ((size_t) 2, model.GetVolumeDifferences().size());
        Assert::IsTrue   (model.GetVolumeDifferences()[0].rows.empty(), L"the first partitions match");
        Assert::AreEqual (kSecond, model.GetVolumeDifferences()[1].firstA);
        Assert::IsNotNull (FindRow (model.GetVolumeDifferences()[1], VolumeDifferenceKind::Changed, L"BETA"));
        Assert::IsTrue   (model.IsDifferent (kSecond + GetDataBlock (volume, L"BETA", 0, 1)), L"a block that differs by position is marked");
    }
};
