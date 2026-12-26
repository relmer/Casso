#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "Devices/Disk/Containers/DiskCopy42Container.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockStripCells.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Core/NumberFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorModelTests
//
//  Block mode over image files in a fake file system: which files open in
//  it, stepping and following links with Back and Forward, highlighting a
//  file's blocks, the 2IMG and Disk Copy 4.2 headers, an Apple Partition
//  Map's bands and volumes, and edits written in place.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockInspectorModelTests)
{
public:

    static constexpr size_t   kBlockBytes  = 512;
    static constexpr size_t   k800KBlocks  = 1600;
    static constexpr size_t   kSeedBytes   = 300;
    static constexpr Byte     kFill        = 0x5A;
    static constexpr int64_t  kTime        = 1'700'000'000;
    static constexpr Word     kLoadAddress = 0x2000;

    static vector<Byte> MakeProDos()
    {
        vector<Byte>  buffer (k800KBlocks * kBlockBytes, 0);
        vector<Byte>  next;
        FilePayload   payload;



        AssertSucceeded (ProDosSkeleton::Write (buffer, "BLOCKS"));

        payload.bytes.assign (kSeedBytes, kFill);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = kLoadAddress;
        payload.hasLoadAddress = true;

        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("SEED"), payload, next));

        return next;
    }


    static void Seed (FakeDiskFileIo & io, const std::string & path, const vector<Byte> & bytes)
    {
        io.files[path]  = bytes;
        io.stamps[path] = { bytes.size(), kTime };
    }


    static void OpenModel (FakeDiskFileIo & io, const std::string & path, BlockInspectorModel & model)
    {
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        AssertSucceeded (BlockImageFile::Open (io, path, file, error));
        AssertSucceeded (model.Open (std::move (file)));
    }


    static const BlockField * FindField (const vector<BlockField> & fields, const std::wstring & label)
    {
        for (const BlockField & field : fields)
        {
            if (field.label == label)
            {
                return &field;
            }
        }

        return nullptr;
    }


    static vector<BlockField> GetFields (BlockInspectorModel & model, uint32_t block)
    {
        BlockInspectorModel::Block  bytes = {};
        vector<BlockField>          fields;



        AssertSucceeded (model.ReadBlock (block, bytes));
        model.GetFields (block, bytes, fields);

        return fields;
    }


    //  An 800K disk with a boot block, two blocks of code and no file system.
    static vector<Byte> MakeBootDisk()
    {
        vector<Byte>  bytes (k800KBlocks * kBlockBytes, 0);



        bytes[0]                   = 0x01;
        bytes[1]                   = 0x86;
        bytes[1 * kBlockBytes]     = 0x78;
        bytes[3 * kBlockBytes - 1] = kFill;

        return bytes;
    }


    TEST_METHOD (NoFileSystem_BlocksAreBootDataOrEmpty)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;



        Seed      (io, "boot.po", MakeBootDisk());
        OpenModel (io, "boot.po", model);

        Assert::IsTrue   (model.HasNoFileSystem());
        Assert::AreEqual (L"Boot block", model.GetMapLabel (0));
        Assert::AreEqual (L"Data",       model.GetMapLabel (1));
        Assert::AreEqual (L"Data",       model.GetMapLabel (2), L"only the block's last byte isn't zero");
        Assert::AreEqual (L"Empty",      model.GetMapLabel (3));
        Assert::AreEqual (L"Empty",      model.GetMapLabel (k800KBlocks - 1));
    }


    TEST_METHOD (NoFileSystem_ABlockZeroThatDoesNotBootIsData)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        vector<Byte>         bytes = MakeBootDisk();



        bytes[1] = 0;

        Seed      (io, "data.po", bytes);
        OpenModel (io, "data.po", model);

        Assert::AreEqual (L"Data", model.GetMapLabel (0));
    }


    TEST_METHOD (NoFileSystem_TheHeaderAndBoxHaveNoFreeOrUsed)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        LPCWSTR              expected[] = { L"Boot block", L"Data", L"Data", L"Empty" };



        Seed      (io, "boot.po", MakeBootDisk());
        OpenModel (io, "boot.po", model);

        for (uint32_t block = 0; block < std::size (expected); block++)
        {
            vector<BlockCapsule>  capsules = BlockHeaderText::BuildCapsules (model, block);
            BlockBoxLabel         label    = BlockHeaderText::BuildBoxLabel (model, block, L"");

            Assert::AreEqual ((size_t) 1, capsules.size());
            Assert::AreEqual (std::wstring (expected[block]), capsules[0].text);
            Assert::IsTrue   (label.full.ends_with (expected[block]));
        }
    }


    TEST_METHOD (NoFileSystem_AStripRunHasBlocksOfOneKind)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;



        Seed      (io, "boot.po", MakeBootDisk());
        OpenModel (io, "boot.po", model);

        Assert::IsTrue   (BlockStripCells::FindLooseRun (model.GetVolumeMap (0), 0) == vector<uint32_t> ({ 0 }));
        Assert::IsTrue   (BlockStripCells::FindLooseRun (model.GetVolumeMap (0), 2) == vector<uint32_t> ({ 1, 2 }));
        Assert::AreEqual (k800KBlocks - 3, BlockStripCells::FindLooseRun (model.GetVolumeMap (0), 3).size());
    }


    TEST_METHOD (WithAFileSystem_AFreeBlockIsFree)
    {
        FakeDiskFileIo        io;
        BlockInspectorModel   model;
        vector<BlockCapsule>  capsules;



        Seed      (io, "disk.po", MakeProDos());
        OpenModel (io, "disk.po", model);

        capsules = BlockHeaderText::BuildCapsules (model, k800KBlocks - 1);

        Assert::IsFalse  (model.HasNoFileSystem());
        Assert::IsTrue   (model.GetMapLabel (0) == nullptr);
        Assert::AreEqual (std::wstring (L"Free"), capsules[0].text);
    }


    TEST_METHOD (IsBlockImage_OpensLargeImagesAndLeavesFloppiesToTheTrackInspector)
    {
        FakeDiskFileIo  io;



        Seed (io, "big.po",    vector<Byte> (k800KBlocks * kBlockBytes));
        Seed (io, "small.po",  vector<Byte> (280 * kBlockBytes));
        Seed (io, "big.dsk",   vector<Byte> (k800KBlocks * kBlockBytes));
        Seed (io, "small.dsk", vector<Byte> (280 * kBlockBytes));

        Assert::IsTrue  (BlockImageFile::IsBlockImage (io, "big.po"));
        Assert::IsFalse (BlockImageFile::IsBlockImage (io, "small.po"));
        Assert::IsTrue  (BlockImageFile::IsBlockImage (io, "big.dsk"), L"an 800K .dsk is a 3.5-inch disk");
        Assert::IsFalse (BlockImageFile::IsBlockImage (io, "small.dsk"));
    }


    TEST_METHOD (IsBlockImage_OpensA525DiskInABlockContainer)
    {
        FakeDiskFileIo  io;
        TwoImgHeader    header;
        vector<Byte>    twoImg;



        header.blockCount = 280;
        TwoImgContainer::Build (header, vector<Byte> (280 * kBlockBytes), twoImg);

        Seed (io, "small.hdv", vector<Byte> (280 * kBlockBytes));
        Seed (io, "small.2mg", twoImg);

        Assert::IsTrue (BlockImageFile::IsBlockImage (io, "small.hdv"), L"the track inspector can't open an .hdv file");
        Assert::IsTrue (BlockImageFile::IsBlockImage (io, "small.2mg"), L"the track inspector can't open a 2IMG file");
    }


    TEST_METHOD (FollowLink_StepsToTheBlockAndBackAndForwardReturn)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        Assert::AreEqual ((uint32_t) k800KBlocks, model.GetBlockCount());
        Assert::IsTrue (model.GetRole (2) == SectorRole::VtocOrKeyBlock);

        model.SelectBlock (2);

        Assert::IsTrue (model.TryFollowLink (2), L"the next-block pointer links to block 3");
        Assert::AreEqual ((uint32_t) 3, model.GetBlock());
        Assert::IsFalse (model.TryFollowLink (0x30), L"an entry's name links nowhere");

        Assert::IsTrue (model.GoBack());
        Assert::AreEqual ((uint32_t) 2, model.GetBlock());
        Assert::IsTrue (model.GoForward());
        Assert::AreEqual ((uint32_t) 3, model.GetBlock());

        model.StepBlock (-10);
        Assert::AreEqual ((uint32_t) 0, model.GetBlock());
        model.StepBlock (100'000);
        Assert::AreEqual ((uint32_t) k800KBlocks - 1, model.GetBlock());
    }


    TEST_METHOD (HighlightFileAt_MarksOnlyThatFilesBlocks)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        uint32_t             data  = 0;
        uint32_t             inner = 0;



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        for (data = 0; data < model.GetBlockCount() && model.GetOwners (data) != L"SEED"; data++)
        {
        }

        Assert::IsNotNull (model.FindMap (data, inner));
        Assert::IsTrue (model.HighlightFileAt (data));
        Assert::AreEqual (std::wstring (L"SEED"), model.GetHighlightedPath());
        Assert::IsTrue (model.IsHighlighted (data));
        Assert::IsFalse (model.IsHighlighted (2));
        Assert::IsFalse (model.HighlightFileAt (2), L"no file uses the volume directory");
    }


    TEST_METHOD (ApplyEdits_WritesTheBlockInPlaceAndUndoWorksBefore)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        std::wstring         error;
        constexpr size_t     kAt = 100;



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        model.SelectBlock (300);

        Assert::IsTrue (model.TypeHexDigit ((int) kAt, true, L'A'));
        Assert::IsTrue (model.TypeHexDigit ((int) kAt, false, L'5'));
        Assert::IsTrue (model.GetEdits().IsChanged (300, (int) kAt));
        Assert::AreEqual (1, model.GetEdits().CountChangedBytes());

        Assert::IsTrue (model.Undo());
        Assert::IsTrue (model.Redo());

        AssertSucceeded (model.ApplyEdits (error));

        Assert::AreEqual ((Byte) 0xA5, io.files["vol.po"][300 * kBlockBytes + kAt]);
        Assert::IsTrue (model.GetEdits().IsEmpty());
    }


    TEST_METHOD (Paste_WritesHexAndTextFromTheOffsetAsOneAction)
    {
        FakeDiskFileIo              io;
        BlockInspectorModel         model;
        int                         overflow = 0;
        BlockInspectorModel::Block  bytes    = {};



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);
        model.SelectBlock (300);

        Assert::AreEqual (2, model.Paste (10, L"A5 5a", false, overflow));
        AssertSucceeded (model.ReadBlock (300, bytes));
        Assert::AreEqual ((Byte) 0xA5, bytes[10]);
        Assert::AreEqual ((Byte) 0x5A, bytes[11]);
        Assert::AreEqual (0, overflow);

        Assert::AreEqual (1, model.Paste (511, L"0102", false, overflow), L"the rest doesn't fit");
        Assert::AreEqual (1, overflow);

        Assert::AreEqual (0, model.Paste (20, L"XY", false, overflow), L"not hex");
        Assert::AreEqual (0, model.Paste (20, L"ABC", false, overflow), L"an odd digit");

        Assert::AreEqual (2, model.Paste (30, L"Hi", true, overflow));
        AssertSucceeded (model.ReadBlock (300, bytes));
        Assert::AreEqual ((Byte) 'H', bytes[30]);

        Assert::IsTrue  (model.Undo());
        AssertSucceeded (model.ReadBlock (300, bytes));
        Assert::AreEqual ((Byte) 0, bytes[30], L"the text paste is one action");
        Assert::AreEqual ((Byte) 0xA5, bytes[10]);
    }


    TEST_METHOD (ApplyEdits_WritesNothingWhenTheFileChanged)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        std::wstring         error;



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        model.SelectBlock (300);
        Assert::IsTrue (model.TypeCharacter (0, L'Q'));

        io.mutateStampOnNextStat = true;

        AssertFailed (model.ApplyEdits (error));

        Assert::IsFalse (error.empty());
        Assert::AreEqual ((Byte) 0, io.files["vol.po"][300 * kBlockBytes]);
        Assert::IsFalse (model.GetEdits().IsEmpty(), L"the edits stay pending");
    }


    TEST_METHOD (ApplyEdits_OnALocked2ImgImage_WritesNothing)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        std::wstring         error;
        vector<Byte>         file;
        TwoImgHeader         header;



        header.flags      = TwoImgHeader::kFlagLocked;
        header.format     = TwoImgHeader::kFormatProDosOrder;
        header.blockCount = (uint32_t) k800KBlocks;
        TwoImgContainer::Build (header, MakeProDos(), file);

        Seed (io, "vol.2mg", file);
        OpenModel (io, "vol.2mg", model);

        model.SelectBlock (300);
        Assert::IsTrue (model.TypeCharacter (0, L'Q'));

        AssertFailed (model.ApplyEdits (error));

        Assert::IsTrue  (error.find (L"write-protected") != std::wstring::npos, error.c_str());
        Assert::IsTrue  (io.files["vol.2mg"] == file);
        Assert::IsFalse (model.GetEdits().IsEmpty(), L"the edits stay pending");
    }


    TEST_METHOD (UndoApplied_PutsTheBlocksBackAndTheEditsAreUnsavedAgain)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        std::wstring         error;
        constexpr size_t     kAt      = 300 * kBlockBytes + 100;
        Byte                 original = 0;



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        original = io.files["vol.po"][kAt];

        model.SelectBlock (300);
        Assert::IsTrue  (model.TypeHexDigit (100, true, L'A'));
        Assert::IsTrue  (model.TypeHexDigit (100, false, L'5'));
        Assert::IsFalse (model.CanUndoApplied());

        Assert::IsTrue   (model.Undo());
        Assert::IsFalse  (model.GetEdits().CanUndo(), L"both digits of the byte undo at once");
        Assert::IsTrue   (model.Redo());

        AssertSucceeded (model.ApplyEdits (error));
        Assert::IsTrue  (model.CanUndoApplied());
        Assert::IsFalse (model.GetEdits().CanUndo(), L"the applied typing isn't pending any more");

        AssertSucceeded (model.UndoApplied (error));
        Assert::AreEqual (original, io.files["vol.po"][kAt]);
        Assert::IsTrue   (model.GetEdits().IsChanged (300, 100), L"the saved edit is unsaved again");
        Assert::IsTrue   (model.GetEdits().CanUndo(), L"with its typing");
        Assert::IsFalse  (model.CanUndoApplied());
        Assert::IsTrue   (model.CanRedoApplied());

        AssertSucceeded (model.RedoApplied (error));
        Assert::AreEqual ((Byte) 0xA5, io.files["vol.po"][kAt]);
        Assert::IsTrue   (model.GetEdits().IsEmpty());
        Assert::IsFalse  (model.CanRedoApplied());
    }


    TEST_METHOD (UndoApplied_WaitsForNoUnsavedChangesAndAChangeEndsRedo)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        std::wstring         error;



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        model.SelectBlock (300);
        Assert::IsTrue (model.TypeCharacter (0, L'Q'));
        AssertSucceeded (model.ApplyEdits (error));

        Assert::IsTrue  (model.TypeCharacter (1, L'R'));
        Assert::IsFalse (model.CanUndoApplied(), L"the newer edit is unsaved");

        Assert::IsTrue  (model.Undo());
        Assert::IsTrue  (model.CanUndoApplied());
        AssertSucceeded (model.UndoApplied (error));
        Assert::IsTrue  (model.CanRedoApplied());

        Assert::IsTrue  (model.TypeCharacter (2, L'S'));
        Assert::IsFalse (model.CanRedoApplied(), L"the unsaved changes differ from the undone save");

        Assert::IsTrue  (model.Undo());
        Assert::IsTrue  (model.CanRedoApplied(), L"the same changes again");
    }


    TEST_METHOD (UndoApplied_WritesNothingWhenTheFileChangedSince)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        std::wstring         error;
        constexpr size_t     kAt     = 300 * kBlockBytes;
        Byte                 applied = 0;



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        model.SelectBlock (300);
        Assert::IsTrue (model.TypeCharacter (0, L'Q'));
        AssertSucceeded (model.ApplyEdits (error));

        applied                  = io.files["vol.po"][kAt];
        io.mutateStampOnNextStat = true;

        AssertFailed (model.UndoApplied (error));
        Assert::IsFalse  (error.empty());
        Assert::AreEqual (applied, io.files["vol.po"][kAt]);
        Assert::IsTrue   (model.CanUndoApplied());
    }


    TEST_METHOD (WriteEditsTo_ChangesOnlyTheCopy)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        std::wstring         error;
        constexpr size_t     kAt = 300 * kBlockBytes + 8;



        Seed (io, "vol.po", MakeProDos());
        Seed (io, "copy.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        model.SelectBlock (300);
        Assert::IsTrue (model.TypeHexDigit (8, true, L'7'));

        AssertSucceeded (model.WriteEditsTo (io, "copy.po", error));
        Assert::AreEqual ((Byte) 0x70, (Byte) (io.files["copy.po"][kAt] & 0xF0));
        Assert::AreNotEqual (io.files["copy.po"][kAt], io.files["vol.po"][kAt]);
        Assert::IsFalse (model.GetEdits().IsEmpty(), L"the edits stay pending");
    }


    TEST_METHOD (UseOtherBlock_MakesTheOtherImagesBytesAPendingEdit)
    {
        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        vector<Byte>                     volume = MakeProDos();
        vector<Byte>                     other  = volume;
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        other[500 * kBlockBytes + 7] ^= 0xFF;

        Seed (io, "a.po", volume);
        Seed (io, "b.po", other);
        OpenModel (io, "a.po", model);

        Assert::IsFalse (model.UseOtherBlock (500), L"not comparing");

        AssertSucceeded (BlockImageFile::Open (io, "b.po", file, error));
        AssertSucceeded (model.CompareWith (std::move (file)));

        Assert::IsTrue   (model.UseOtherBlock (500));
        Assert::IsTrue   (model.GetEdits().IsChanged (500, 7));
        Assert::AreEqual (1, model.GetEdits().CountChangedBytes());
    }


    TEST_METHOD (TwoImg_HeaderIsAnnotatedAndBlocksAreThePayloads)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        vector<Byte>         volume = MakeProDos();
        vector<Byte>         file;
        TwoImgHeader         header;
        vector<BlockField>   fields;



        header.blockCount = (uint32_t) k800KBlocks;
        TwoImgContainer::Build (header, volume, file);

        Seed (io, "vol.2mg", file);
        Assert::IsTrue (BlockImageFile::IsBlockImage (io, "vol.2mg"));

        OpenModel (io, "vol.2mg", model);

        Assert::IsTrue (model.GetFile().GetKind() == BlockContainerKind::TwoImg);
        Assert::IsTrue (model.GetRole (2) == SectorRole::VtocOrKeyBlock);

        model.GetFile().AnnotateHeader (fields);

        Assert::IsNotNull (FindField (fields, L"2IMG: blocks"));
        Assert::AreEqual (L"$00000640 (" + NumberFormat::FormatInteger (1600) + L")", FindField (fields, L"2IMG: blocks")->value);
        Assert::AreEqual (std::wstring (L"\"2IMG\""), FindField (fields, L"2IMG: magic")->value);
    }


    TEST_METHOD (DiskCopy_ChecksumsAreCheckedAndTheDataSumIsWrittenAfterAnEdit)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        vector<Byte>         volume = MakeProDos();
        vector<Byte>         file;
        DiskCopy42Header     header;
        vector<BlockField>   fields;
        std::wstring         error;



        header.name = "Blocks";
        header.tags.assign (k800KBlocks * DiskCopy42Container::kTagBytesPerBlock, 0x11);
        DiskCopy42Container::Build (header, volume, file);

        Seed (io, "vol.dc42", file);
        OpenModel (io, "vol.dc42", model);

        model.GetFile().AnnotateHeader (fields);

        Assert::IsTrue (FindField (fields, L"Disk Copy: data checksum")->value.ends_with (L", matches"));
        Assert::IsTrue (FindField (fields, L"Disk Copy: tag checksum")->value.ends_with (L", matches"));
        Assert::AreEqual (std::wstring (L"\"Blocks\""), FindField (fields, L"Disk Copy: disk name")->value);

        model.SelectBlock (400);
        Assert::IsTrue (model.TypeHexDigit (0, true, L'F'));
        AssertSucceeded (model.ApplyEdits (error));

        model.GetFile().AnnotateHeader (fields);

        Assert::IsTrue (FindField (fields, L"Disk Copy: data checksum")->value.ends_with (L", matches"));
        Assert::AreEqual ((Byte) 0xF0, io.files["vol.dc42"][84 + 400 * kBlockBytes]);
    }


    TEST_METHOD (PartitionMap_HasBandsAndAVolumeOverTheOuterBlocks)
    {
        constexpr uint32_t  kFirst  = 64;
        constexpr uint32_t  kBlocks = kFirst + (uint32_t) k800KBlocks;

        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        vector<Byte>         disk ((size_t) kBlocks * kBlockBytes, 0);
        vector<Byte>         hfs;
        vector<BlockField>   fields;
        const BlockField   * first = nullptr;

        auto  putLong = [&] (size_t at, uint32_t value) { disk[at] = (Byte) (value >> 24); disk[at + 1] = (Byte) (value >> 16); disk[at + 2] = (Byte) (value >> 8); disk[at + 3] = (Byte) value; };
        auto  putText = [&] (size_t at, const char * text) { std::copy (text, text + strlen (text), disk.begin() + (ptrdiff_t) at); };



        disk[0] = 'E'; disk[1] = 'R'; disk[2] = 0x02; disk[3] = 0x00;
        putLong (4, kBlocks);

        for (uint32_t entry = 1; entry <= 2; entry++)
        {
            size_t  at = entry * kBlockBytes;

            disk[at] = 'P'; disk[at + 1] = 'M';
            putLong (at + 4, 2);
        }

        putLong (kBlockBytes + 8, 1);
        putLong (kBlockBytes + 12, 63);
        putText (kBlockBytes + 16, "Apple");
        putText (kBlockBytes + 48, "Apple_partition_map");

        putLong (2 * kBlockBytes + 8, kFirst);
        putLong (2 * kBlockBytes + 12, (uint32_t) k800KBlocks);
        putText (2 * kBlockBytes + 16, "Untitled");
        putText (2 * kBlockBytes + 48, "Apple_HFS");

        AssertSucceeded (HfsWriter::Format (hfs, k800KBlocks, "Untitled"));
        std::copy (hfs.begin(), hfs.end(), disk.begin() + (ptrdiff_t) kFirst * kBlockBytes);

        Seed (io, "disk.hd", disk);
        OpenModel (io, "disk.hd", model);

        Assert::AreEqual ((size_t) 3, model.GetBands().size());
        Assert::AreEqual (std::wstring (L"Untitled (Apple_HFS)"), model.GetBands()[2].label);
        Assert::AreEqual (0, model.GetBands()[2].volume);
        Assert::IsTrue (model.GetRole (1) == SectorRole::VtocOrKeyBlock);
        Assert::IsTrue (model.GetRole (kFirst + 2) == SectorRole::VtocOrKeyBlock);
        Assert::AreEqual (L"Driver descriptor", model.GetMapLabel (0));
        Assert::AreEqual (L"Partition map",     model.GetMapLabel (1));
        Assert::IsNull   (model.GetMapLabel (kFirst));

        fields = GetFields (model, 2);
        first  = FindField (fields, L"Partition map: first block");

        Assert::IsNotNull (first);
        Assert::AreEqual ((int64_t) kFirst, first->link);

        fields = GetFields (model, kFirst + 2);

        Assert::IsTrue (FindField (fields, L"Catalog file, extent 1 start")->link > (int64_t) kFirst, L"a link inside the partition is in the image's block numbers");
    }


    TEST_METHOD (CompareWith_FindsTheBlocksThatDiffer)
    {
        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        vector<Byte>                     volume = MakeProDos();
        vector<Byte>                     other  = volume;
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;
        uint32_t                         block  = 0;



        other[500 * kBlockBytes + 7] ^= 0xFF;
        other[900 * kBlockBytes]     ^= 0x01;

        Seed (io, "a.po", volume);
        Seed (io, "b.po", other);
        OpenModel (io, "a.po", model);

        AssertSucceeded (BlockImageFile::Open (io, "b.po", file, error));
        AssertSucceeded (model.CompareWith (std::move (file)));

        Assert::AreEqual ((size_t) 2, model.CountDifferent());
        Assert::IsTrue (model.IsDifferent (500));
        Assert::IsFalse (model.IsDifferent (501));

        Assert::IsTrue (model.FindDifference (true, block));
        Assert::AreEqual (500u, block);

        model.SelectBlock (block);

        Assert::IsTrue (model.FindDifference (true, block));
        Assert::AreEqual (900u, block);
        Assert::IsTrue (model.FindDifference (false, block));
        Assert::AreEqual (900u, block, L"back from 500 wraps to the last difference");
    }


    TEST_METHOD (CompareWith_ACanceledComparisonEndsIt)
    {
        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        vector<Byte>                     volume = MakeProDos();
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;
        BlockJobProgress                 progress;



        Seed (io, "a.po", volume);
        Seed (io, "b.po", volume);
        OpenModel (io, "a.po", model);

        AssertSucceeded (BlockImageFile::Open (io, "b.po", file, error));

        progress.isCanceled = true;

        Assert::AreEqual (E_ABORT, model.CompareWith (std::move (file), &progress));
        Assert::IsFalse  (model.IsComparing());
    }


    //  Rows of every volume's comparison, for checking that a recompare
    //  updates the by-file results as well as the block numbers.
    static size_t CountRows (const BlockInspectorModel & model)
    {
        size_t  rows = 0;



        for (const VolumeDifferences & volume : model.GetVolumeDifferences())
        {
            rows += volume.rows.size();
        }

        return rows;
    }


    TEST_METHOD (Recompare_AnEditInEitherImageIsADifference)
    {
        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        vector<Byte>                     volume = MakeProDos();
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;



        Seed (io, "a.po", volume);
        Seed (io, "b.po", volume);
        OpenModel (io, "a.po", model);

        AssertSucceeded (BlockImageFile::Open (io, "b.po", file, error));
        AssertSucceeded (model.CompareWith (std::move (file)));

        Assert::AreEqual ((size_t) 0, model.CountDifferent());
        Assert::AreEqual ((size_t) 0, CountRows (model), L"identical images have no rows");

        model.SelectBlock (500);
        Assert::IsTrue (model.TypeHexDigit (7, true, (volume[500 * kBlockBytes + 7] & 0xF0) == 0xA0 ? L'B' : L'A'));
        AssertSucceeded (model.Recompare());

        Assert::IsTrue   (model.IsDifferent (500), L"A's pending edit is compared");
        Assert::AreEqual ((size_t) 1, model.CountDifferent());
        Assert::IsTrue   (CountRows (model) > 0, L"and the by-file comparison has it");

        model.DiscardEdits();
        Assert::IsTrue (model.GetOtherModel()->TypeAt (600, 3, true, true, (volume[600 * kBlockBytes + 3] & 0xF0) == 0xA0 ? L'B' : L'A'));
        AssertSucceeded (model.Recompare());

        Assert::IsFalse  (model.IsDifferent (500));
        Assert::IsTrue   (model.IsDifferent (600), L"B's pending edit is compared");
        Assert::AreEqual ((size_t) 1, model.CountDifferent());
    }


    TEST_METHOD (Recompare_ASaveInEitherImageIsCompared)
    {
        constexpr wchar_t  kpszDigits[] = L"0123456789ABCDEF";

        FakeDiskFileIo                   io;
        BlockInspectorModel              model;
        vector<Byte>                     volume = MakeProDos();
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;
        Byte                             saved  = 0;



        Seed (io, "a.po", volume);
        Seed (io, "b.po", volume);
        OpenModel (io, "a.po", model);

        AssertSucceeded (BlockImageFile::Open (io, "b.po", file, error));
        AssertSucceeded (model.CompareWith (std::move (file)));

        model.SelectBlock (500);
        Assert::IsTrue  (model.TypeHexDigit (7, true, (volume[500 * kBlockBytes + 7] & 0xF0) == 0xA0 ? L'B' : L'A'));
        AssertSucceeded (model.ApplyEdits (error));

        Assert::IsTrue   (model.IsDifferent (500), L"A's save is compared");
        Assert::IsTrue   (CountRows (model) > 0, L"and the by-file comparison has it");

        saved = io.files["a.po"][500 * kBlockBytes + 7];

        Assert::IsTrue  (model.GetOtherModel()->TypeAt (500, 7, true, true, kpszDigits[saved >> 4]));
        (void) model.GetOtherModel()->TypeAt (500, 7, true, false, kpszDigits[saved & 0x0F]);
        AssertSucceeded (model.GetOtherModel()->ApplyEdits (error));
        AssertSucceeded (model.Recompare());

        Assert::AreEqual (io.files["a.po"][500 * kBlockBytes + 7], io.files["b.po"][500 * kBlockBytes + 7], L"B saved the same byte");
        Assert::IsFalse  (model.IsDifferent (500), L"B's save is compared");
        Assert::AreEqual ((size_t) 0, CountRows (model));
    }


    TEST_METHOD (LoadBlock_LoadsTheBlockUntilAWriteClearsIt)
    {
        FakeDiskFileIo       io;
        BlockInspectorModel  model;
        std::wstring         error;



        Seed (io, "vol.po", MakeProDos());
        OpenModel (io, "vol.po", model);

        Assert::IsFalse (model.IsLoaded (700));

        model.LoadBlock (700);
        model.SelectBlock (700);

        Assert::IsTrue (model.IsLoaded (700));
        Assert::IsTrue (model.TypeHexDigit (0, true, L'A'));

        AssertSucceeded (model.ApplyEdits (error));

        Assert::IsFalse (model.IsLoaded (700), L"read again after the write");
    }


    TEST_METHOD (Worker_RunsJobsInOrderAndCompletionsOnRunFinished)
    {
        BlockInspectorWorker  worker;
        std::vector<int>      order;
        std::mutex            lock;
        int                   finished  = 0;
        std::wstring          label;
        bool                  canCancel = false;
        uint64_t              done      = 0;
        uint64_t              total     = 0;



        worker.Queue ({ L"", false, [&] (BlockJobProgress &) { std::lock_guard<std::mutex> guard (lock); order.push_back (1); }, [&] () { finished++; } });
        worker.Queue ({ L"Long", true, [&] (BlockJobProgress &) { std::lock_guard<std::mutex> guard (lock); order.push_back (2); }, [&] () { finished++; } });
        worker.WaitForWork();

        Assert::AreEqual ((size_t) 2, order.size());
        Assert::AreEqual (1, order[0]);
        Assert::AreEqual (2, order[1]);
        Assert::AreEqual (0, finished, L"no completion runs on the worker's thread");
        Assert::IsTrue   (worker.IsBusy(), L"busy until the completions run");
        Assert::IsFalse  (worker.TryGetLongJob (label, canCancel, done, total));

        worker.RunFinished();

        Assert::AreEqual (2, finished);
        Assert::IsFalse  (worker.IsBusy());
    }


    TEST_METHOD (Worker_CancelsARunningJobAndReportsItsProgress)
    {
        BlockInspectorWorker     worker;
        std::mutex               lock;
        std::condition_variable  changed;
        bool                     isStarted  = false;
        bool                     isCanceled = false;
        std::wstring             label;
        bool                     canCancel  = false;
        uint64_t                 done       = 0;
        uint64_t                 total      = 0;



        worker.Queue ({ L"Finding", true,
                        [&] (BlockJobProgress & progress)
                        {
                            progress.total = 10;
                            progress.done  = 3;

                            {
                                std::lock_guard<std::mutex>  guard (lock);

                                isStarted = true;
                            }

                            changed.notify_all();

                            while (!progress.IsCanceled())
                            {
                                std::this_thread::yield();
                            }

                            isCanceled = true;
                        },
                        nullptr });

        {
            std::unique_lock<std::mutex>  guard (lock);

            Assert::IsTrue (changed.wait_for (guard, std::chrono::seconds (5), [&] () { return isStarted; }));
        }

        Assert::IsTrue   (worker.TryGetLongJob (label, canCancel, done, total));
        Assert::AreEqual (std::wstring (L"Finding"), label);
        Assert::IsTrue   (canCancel);
        Assert::AreEqual ((uint64_t) 10, total);

        worker.Cancel();
        worker.WaitForWork();

        Assert::IsTrue (isCanceled);
    }
};
