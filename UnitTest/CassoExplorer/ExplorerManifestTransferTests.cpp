#include "Pch.h"

#include "ExplorerWindowPartsRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestTransferTests
//
//  Files moved and copied between host folders in Casso Explorer, by a paste,
//  a drop and an undo, and the Full Send manifests of both folders.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerManifestTransferTests)
{
public:

    TEST_METHOD (Paste_OfACutImage_MovesItsRow)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        Move  (rig, "0001.dsk", "0001 (2).dsk");
        Paste (rig, true, S_OK, { { L"0001.dsk", L"0001 (2).dsk" } });

        Assert::AreEqual (std::string ("0002.woz"), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string ("0001 (2).dsk"), ListFiles (rig, kTo), L"The row has the file's new name");
    }


    TEST_METHOD (Paste_OfACopiedImage_AddsItsRow)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        Copy  (rig, "0001.dsk", "0001.dsk");
        Paste (rig, false, S_OK, { { L"0001.dsk", L"0001.dsk" } });

        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string ("0001.dsk"), ListFiles (rig, kTo));
    }


    //  Of two cut files, one arrived before the paste was canceled.
    TEST_METHOD (Paste_ThatWasCanceled_MovesOnlyTheRowsOfFilesThatArrived)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        Move  (rig, "0001.dsk", "0001.dsk");
        Paste (rig, true, HRESULT_FROM_WIN32 (ERROR_CANCELLED), { { L"0001.dsk", L"0001.dsk" }, { L"0002.woz", L"0002.woz" } });

        Assert::AreEqual (std::string ("0002.woz"), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string ("0001.dsk"), ListFiles (rig, kTo));
    }


    TEST_METHOD (Paste_OfACutRawCapture_MovesItsReads)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        Move  (rig, "0002.woz", "0002.woz");
        rig.io.files[Path (kTo, "0002.reads")] = { 9 };
        Paste (rig, true, S_OK, { { L"0002.woz", L"0002.woz" } });

        Assert::IsFalse  (rig.io.Exists (Path (kFrom, "0002.reads")));
        Assert::IsTrue   (rig.io.files[Path (kTo, "0002.reads")]     == std::vector<Byte> { 7 });
        Assert::IsTrue   (rig.io.files[Path (kTo, "0002 (2).reads")] == std::vector<Byte> { 9 });
        Assert::AreEqual ((size_t) 2, rig.parts->undo.GetLast().paths.size(), L"An undo moves the reads back too");
    }


    //  The reads were cut too, and Windows renamed only the image.
    TEST_METHOD (Paste_OfARawCaptureAndItsReads_PairsTheirNames)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        Move  (rig, "0002.woz",   "0002 (2).woz");
        Move  (rig, "0002.reads", "0002.reads");
        Paste (rig, true, S_OK, { { L"0002.reads", L"0002.reads" }, { L"0002.woz", L"0002 (2).woz" } });

        Assert::IsTrue   (rig.io.files[Path (kTo, "0002 (2).reads")] == std::vector<Byte> { 7 });
        Assert::IsFalse  (rig.io.Exists (Path (kTo, "0002.reads")));
        Assert::AreEqual ((size_t) 2, rig.parts->undo.GetLast().paths.size());
    }


    //  A folder's manifest moves with it as an ordinary file.
    TEST_METHOD (Paste_OfACutFolder_LeavesItsManifestAlone)
    {
        ExplorerWindowPartsRig        rig;
        IShellItemVerbs::PasteResult  pasted;
        std::vector<Byte>             before;



        Prepare (rig);
        before = rig.io.files[Path (kFrom, FullSendManifest::kFileName)];

        for (const char * name : { "0001.dsk", "0002.woz", "0002.reads", FullSendManifest::kFileName })
        {
            rig.io.files[std::string (kTo) + "\\Sends\\" + name] = rig.io.files[Path (kFrom, name)];
            AssertSucceeded (rig.io.Remove (Path (kFrom, name)));
        }

        pasted.moved   = true;
        pasted.sources = { L"C:\\Sends" };
        pasted.created = { L"D:\\Disks\\Sends" };
        rig.parts->manifestSync.NoteTransfers (pasted);

        Assert::IsTrue  (rig.io.files[std::string (kTo) + "\\Sends\\" + FullSendManifest::kFileName] == before);
        Assert::IsFalse (rig.io.Exists (Path (kTo, FullSendManifest::kFileName)));
        Assert::IsFalse (rig.io.Exists ("C:\\" + std::string (FullSendManifest::kFileName)));
    }


    TEST_METHOD (UndoOfAMove_MovesTheRowBack)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        Move  (rig, "0001.dsk", "0001.dsk");
        Paste (rig, true, S_OK, { { L"0001.dsk", L"0001.dsk" } });

        Undo (rig);

        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string(), ListFiles (rig, kTo));
    }


    TEST_METHOD (UndoOfACopy_RemovesTheRow)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        Copy  (rig, "0001.dsk", "0001.dsk");
        Paste (rig, false, S_OK, { { L"0001.dsk", L"0001.dsk" } });

        Undo (rig);

        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string(), ListFiles (rig, kTo));
    }


    //  The manifest a move or a copy created goes to the Recycle Bin when its
    //  undo removes the last row.
    TEST_METHOD (Undo_OfTheMoveOrCopyThatCreatedTheManifest_RecyclesIt)
    {
        for (bool isMove : { true, false })
        {
            ExplorerWindowPartsRig  rig;

            Prepare  (rig);
            Transfer (rig, isMove, "0001.dsk");
            Assert::IsTrue (rig.io.Exists (Path (kTo, FullSendManifest::kFileName)));

            std::vector<std::wstring>  recycled = Undo (rig);

            Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
            Assert::IsFalse  (rig.io.Exists (Path (kTo, FullSendManifest::kFileName)));
            Assert::IsFalse  (recycled.empty());
            Assert::AreEqual (std::wstring (L"D:\\Disks\\manifest.fullsend"), recycled.back());
        }
    }


    TEST_METHOD (Undo_WithAnEmptyManifestThereBefore_LeavesIt)
    {
        for (bool isMove : { true, false })
        {
            ExplorerWindowPartsRig  rig;

            Prepare (rig);
            AssertSucceeded (rig.io.WriteAllBytes (Path (kTo, FullSendManifest::kFileName), FullSendManifest().Format()));

            Transfer (rig, isMove, "0001.dsk");
            Assert::AreEqual (std::string ("0001.dsk"), ListFiles (rig, kTo));
            Undo (rig);

            Assert::IsTrue   (rig.io.Exists (Path (kTo, FullSendManifest::kFileName)));
            Assert::AreEqual (std::string(), ListFiles (rig, kTo));
        }
    }


    //  A row added to the new manifest since, as by a Full Send to the folder.
    TEST_METHOD (Undo_WithAnotherRowInTheNewManifest_LeavesIt)
    {
        for (bool isMove : { true, false })
        {
            ExplorerWindowPartsRig  rig;
            FullSendManifest        manifest;
            FullSendRow             row;

            Prepare  (rig);
            Transfer (rig, isMove, "0001.dsk");

            AssertSucceeded (manifest.Parse (rig.io.files[Path (kTo, FullSendManifest::kFileName)]));
            row             = manifest.GetRows()[0];
            row.sequence    = 2;
            row.file        = "0009.dsk";
            row.fingerprint = std::string (64, 'e');
            row.hash        = std::string (64, 'e');
            manifest.Add (row);
            AssertSucceeded (rig.io.WriteAllBytes (Path (kTo, FullSendManifest::kFileName), manifest.Format()));

            Undo (rig);

            Assert::AreEqual (std::string ("0009.dsk"), ListFiles (rig, kTo));
        }
    }


    //  Two copies, undone in turn. Only the first created the manifest, and
    //  its undo is the one that removes it.
    TEST_METHOD (Undo_OfTwoCopiesInTurn_RecyclesTheManifestAfterTheFirstCopys)
    {
        ExplorerWindowPartsRig  rig;



        Prepare  (rig);
        Transfer (rig, false, "0001.dsk");
        Transfer (rig, false, "0002.woz");

        Undo (rig);
        Assert::AreEqual (std::string ("0001.dsk"), ListFiles (rig, kTo));

        Undo (rig);
        Assert::IsFalse (rig.io.Exists (Path (kTo, FullSendManifest::kFileName)));
    }


    //  A step whose undo was canceled can be undone later, manifest included.
    TEST_METHOD (Undo_ThatWasCanceled_LeavesTheManifestForTheNextUndo)
    {
        ExplorerWindowPartsRig  rig;



        Prepare  (rig);
        Transfer (rig, false, "0001.dsk");

        rig.verbs->onRecycleCopies = [] (const std::vector<std::wstring> &) { return HRESULT_FROM_WIN32 (ERROR_CANCELLED); };
        rig.parts->undo.UndoLast();
        Assert::AreEqual (std::string ("0001.dsk"), ListFiles (rig, kTo));

        Undo (rig);
        Assert::IsFalse (rig.io.Exists (Path (kTo, FullSendManifest::kFileName)));
    }


    //  Each row is removed from the manifest in turn, and the manifest is
    //  recycled with the last. The undos bring both rows back, in a new hidden manifest.
    TEST_METHOD (Move_OfTheLastListedImage_RecyclesItsFoldersManifest)
    {
        ExplorerWindowPartsRig     rig;
        std::vector<std::wstring>  recycled;



        Prepare (rig);
        RecycleInMemory (rig, recycled);

        Transfer (rig, true, "0001.dsk");
        Assert::IsTrue   (recycled.empty());
        Assert::AreEqual (std::string ("0002.woz"), ListFiles (rig, kFrom));

        Transfer (rig, true, "0002.woz");
        Assert::AreEqual ((size_t) 1, recycled.size());
        Assert::AreEqual (std::wstring (L"C:\\Sends\\manifest.fullsend"), recycled[0]);
        Assert::IsFalse  (rig.io.Exists (Path (kFrom, FullSendManifest::kFileName)));

        rig.io.hiddenFiles.clear();
        Undo (rig);
        Assert::AreEqual (std::string ("0002.woz"), ListFiles (rig, kFrom));
        Assert::IsTrue   (rig.io.hiddenFiles[Path (kFrom, FullSendManifest::kFileName)], L"The new manifest is hidden");

        Undo (rig);
        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
    }


    TEST_METHOD (Copy_OfEveryListedImage_LeavesTheManifest)
    {
        ExplorerWindowPartsRig     rig;
        std::vector<std::wstring>  recycled;



        Prepare (rig);
        RecycleInMemory (rig, recycled);

        Transfer (rig, false, "0001.dsk");
        Transfer (rig, false, "0002.woz");

        Assert::IsTrue   (recycled.empty());
        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
    }


    TEST_METHOD (Delete_OfTheLastListedImage_RecyclesTheManifestUntilRestored)
    {
        ExplorerWindowPartsRig     rig;
        std::vector<std::wstring>  recycled;



        Prepare (rig);
        RecycleInMemory (rig, recycled);

        AssertSucceeded (rig.io.Remove (Path (kFrom, "0001.dsk")));
        rig.parts->manifestSync.NoteDeletes ({ L"C:\\Sends\\0001.dsk" });
        Assert::IsTrue (recycled.empty(), L"0002.woz is listed");

        AssertSucceeded (rig.io.Remove (Path (kFrom, "0002.woz")));
        rig.parts->manifestSync.NoteDeletes ({ L"C:\\Sends\\0002.woz" });
        Assert::AreEqual ((size_t) 1, recycled.size());
        Assert::IsFalse  (rig.io.Exists (Path (kFrom, FullSendManifest::kFileName)));

        rig.io.hiddenFiles.clear();
        rig.parts->manifestSync.NoteRestores ({ L"C:\\Sends\\0002.woz" });
        rig.parts->manifestSync.NoteRestores ({ L"C:\\Sends\\0001.dsk" });
        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
        Assert::IsTrue   (rig.io.hiddenFiles[Path (kFrom, FullSendManifest::kFileName)]);
    }


    //  Both rows go in one deletion, and the manifest is recycled once.
    TEST_METHOD (Delete_OfEveryListedImage_RecyclesTheManifestOnce)
    {
        ExplorerWindowPartsRig     rig;
        std::vector<std::wstring>  recycled;



        Prepare (rig);
        RecycleInMemory (rig, recycled);

        AssertSucceeded (rig.io.Remove (Path (kFrom, "0001.dsk")));
        AssertSucceeded (rig.io.Remove (Path (kFrom, "0002.woz")));
        rig.parts->manifestSync.NoteDeletes ({ L"C:\\Sends\\0001.dsk", L"C:\\Sends\\0002.woz" });

        Assert::AreEqual ((size_t) 1, recycled.size());
    }


    //  A folder's manifest with no rows is left alone by the deletion, move
    //  and rename of files it doesn't list.
    TEST_METHOD (AnEmptyManifest_IsLeftByChangesToUnlistedFiles)
    {
        ExplorerWindowPartsRig     rig;
        std::vector<std::wstring>  recycled;
        std::string                manifest = Path (kFrom, FullSendManifest::kFileName);



        Prepare (rig);
        RecycleInMemory (rig, recycled);
        AssertSucceeded (rig.io.WriteAllBytes (manifest, FullSendManifest().Format()));

        Transfer (rig, true, "0001.dsk");
        rig.parts->manifestSync.NoteRename (L"C:\\Sends\\0002.woz", L"Game.woz");
        AssertSucceeded (rig.io.Remove (Path (kFrom, "0002.woz")));
        rig.parts->manifestSync.NoteDeletes ({ L"C:\\Sends\\0002.woz" });

        Assert::IsTrue (recycled.empty());
        Assert::IsTrue (rig.io.Exists (manifest));
    }


    //  With no Recycle Bin, the move is done and the manifest has no rows.
    TEST_METHOD (Move_WhoseManifestCantBeRecycled_IsDone)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        rig.verbs->onRecycleCopies = [] (const std::vector<std::wstring> &) { return E_FAIL; };

        Transfer (rig, true, "0001.dsk");
        Transfer (rig, true, "0002.woz");

        Assert::IsTrue   (rig.io.Exists (Path (kFrom, FullSendManifest::kFileName)));
        Assert::AreEqual (std::string(), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kTo));
    }


    TEST_METHOD (Drop_ThatMovesTheLastListedImage_RecyclesTheManifest)
    {
        ExplorerWindowPartsRig     rig;
        std::vector<std::wstring>  recycled;



        Prepare (rig);
        RecycleInMemory (rig, recycled);
        rig.parts->manifestSync.ExpectTransfers ({ L"C:\\Sends\\0001.dsk", L"C:\\Sends\\0002.woz" }, L"D:\\Disks", 1000);

        Move (rig, "0001.dsk", "0001.dsk");
        rig.parts->manifestSync.ResolveTransfers (1000);
        Assert::IsTrue (recycled.empty());

        Move (rig, "0002.woz", "0002.woz");
        rig.parts->manifestSync.ResolveTransfers (3000);
        Assert::AreEqual ((size_t) 1, recycled.size());
        Assert::IsFalse  (rig.io.Exists (Path (kFrom, FullSendManifest::kFileName)));
        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kTo));
    }


    //  Windows writes the file after the drop returns, under another name, as
    //  another disk's image has its name.
    TEST_METHOD (Drop_ThatMovesTheImageLater_MovesItsRowOnceItArrives)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        rig.io.files[Path (kTo, "0001.dsk")]  = { 5 };
        rig.io.stamps[Path (kTo, "0001.dsk")] = FileStamp { 1, 50 };

        rig.parts->manifestSync.ExpectTransfers ({ L"C:\\Sends\\0001.dsk" }, L"D:\\Disks", 1000);
        rig.parts->manifestSync.ResolveTransfers (1000);
        Assert::IsFalse (rig.io.Exists (Path (kTo, FullSendManifest::kFileName)), L"Nothing has arrived");

        Move (rig, "0001.dsk", "0001 (2).dsk");
        rig.parts->manifestSync.ResolveTransfers (3000);

        Assert::AreEqual (std::string ("0002.woz"), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string ("0001 (2).dsk"), ListFiles (rig, kTo));
    }


    //  To another drive, Windows copies a file and then deletes the source.
    TEST_METHOD (Drop_ThatCopiesThenDeletes_MovesTheRow)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        rig.parts->manifestSync.ExpectTransfers ({ L"C:\\Sends\\0002.woz" }, L"D:\\Disks", 1000);

        Copy (rig, "0002.woz", "0002.woz");
        rig.parts->manifestSync.ResolveTransfers (1000);
        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string ("0002.woz"), ListFiles (rig, kTo));

        AssertSucceeded (rig.io.Remove (Path (kFrom, "0002.woz")));
        rig.parts->manifestSync.ResolveTransfers (3000);
        Assert::AreEqual (std::string ("0001.dsk"), ListFiles (rig, kFrom));
        Assert::AreEqual (std::string ("0002.woz"), ListFiles (rig, kTo));
        Assert::IsTrue   (rig.io.Exists  (Path (kTo,   "0002.reads")));
        Assert::IsFalse  (rig.io.Exists  (Path (kFrom, "0002.reads")));
    }


    //  A copied image deleted in Casso Explorer soon after can be restored
    //  with its row and its reads.
    TEST_METHOD (Drop_OfACopyWhoseSourceIsDeletedLater_LeavesTheReadsForARestore)
    {
        ExplorerWindowPartsRig  rig;



        Prepare (rig);
        rig.parts->manifestSync.ExpectTransfers ({ L"C:\\Sends\\0002.woz" }, L"D:\\Disks", 1000);
        Copy (rig, "0002.woz", "0002.woz");
        rig.parts->manifestSync.ResolveTransfers (1000);

        AssertSucceeded (rig.io.Remove (Path (kFrom, "0002.woz")));
        rig.parts->manifestSync.NoteDeletes ({ L"C:\\Sends\\0002.woz" });
        rig.parts->manifestSync.ResolveTransfers (3000);
        rig.parts->manifestSync.NoteRestores ({ L"C:\\Sends\\0002.woz" });

        Assert::IsTrue   (rig.io.Exists (Path (kFrom, "0002.reads")));
        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
    }


    //  A file with the image's name and other bytes isn't the dropped one, and
    //  a canceled drop isn't looked for after kExpectedMs.
    TEST_METHOD (Drop_ThatWasCanceled_ChangesNoManifest)
    {
        ExplorerWindowPartsRig  rig;
        uint64_t                late = 1000 + ExplorerManifestSync::kExpectedMs;



        Prepare (rig);
        rig.parts->manifestSync.ExpectTransfers ({ L"C:\\Sends\\0001.dsk" }, L"D:\\Disks", 1000);
        AssertSucceeded (rig.io.WriteAllBytes (Path (kTo, "0001.dsk"), { 5 }));
        rig.parts->manifestSync.ResolveTransfers (late);

        Copy (rig, "0001.dsk", "0001 (2).dsk");
        rig.parts->manifestSync.ResolveTransfers (late);

        Assert::AreEqual (std::string ("0001.dsk,0002.woz"), ListFiles (rig, kFrom));
        Assert::IsFalse  (rig.io.Exists (Path (kTo, FullSendManifest::kFileName)));
    }


private:
    static constexpr const char  * kFrom = "C:\\Sends";
    static constexpr const char  * kTo   = "D:\\Disks";


    static std::string  Path (const std::string & folder, const std::string & name)
    {
        return folder + "\\" + name;
    }


    //  A sector image, and a raw capture with its reads, in a Full Send folder.
    static void  Prepare (ExplorerWindowPartsRig & rig)
    {
        FullSendManifest  manifest;
        int               sequence = 0;



        for (const char * name : { "0001.dsk", "0002.woz" })
        {
            FullSendRow  row;

            row.sequence    = ++sequence;
            row.file        = name;
            row.fingerprint = std::string (64, (char) ('a' + sequence));
            row.hash        = std::string (64, (char) ('a' + sequence));
            row.time        = "2026-11-08T10:00:00";
            row.status      = FullSendManifest::kStatusSent;
            manifest.Add (row);

            AssertSucceeded (rig.io.WriteAllBytes (Path (kFrom, name), { (Byte) sequence, 1, 2 }));
        }

        AssertSucceeded (rig.io.WriteAllBytes (Path (kFrom, "0002.reads"), { 7 }));
        AssertSucceeded (rig.io.WriteAllBytes (Path (kFrom, FullSendManifest::kFileName), manifest.Format()));
        rig.Open();
    }


    static void  Copy (ExplorerWindowPartsRig & rig, const char * name, const char * newName)
    {
        AssertSucceeded (rig.io.WriteAllBytes (Path (kTo, newName), rig.io.files[Path (kFrom, name)]));
    }


    static void  Move (ExplorerWindowPartsRig & rig, const char * name, const char * newName)
    {
        Copy (rig, name, newName);
        AssertSucceeded (rig.io.Remove (Path (kFrom, name)));
    }


    //  A file moved or copied by a paste, under the same name.
    static void  Transfer (ExplorerWindowPartsRig & rig, bool isMove, const char * name)
    {
        std::wstring  wide = TextEncoding::NarrowToWide (name);



        Copy (rig, name, name);

        if (isMove)
        {
            AssertSucceeded (rig.io.Remove (Path (kFrom, name)));
        }

        Paste (rig, isMove, S_OK, { { wide, wide } });
    }


    //  A shell that recycles by removing the files from memory, and adds their
    //  paths to `ioRecycled`.
    static void  RecycleInMemory (ExplorerWindowPartsRig & rig, std::vector<std::wstring> & ioRecycled)
    {
        rig.verbs->onRecycleCopies = [&rig, &ioRecycled] (const std::vector<std::wstring> & paths)
        {
            for (const std::wstring & path : paths)
            {
                AssertSucceeded (rig.io.Remove (TextEncoding::WideToNarrow (path)));
                ioRecycled.push_back (path);
            }

            return S_OK;
        };
    }


    //  Undoes the last step, with a shell that moves and recycles the files
    //  in memory. Returns the paths recycled.
    static std::vector<std::wstring>  Undo (ExplorerWindowPartsRig & rig)
    {
        std::vector<std::wstring>  recycled;



        rig.verbs->onMoveItemsTo = [&rig] (const std::vector<std::wstring> & paths, const std::vector<std::wstring> & targets, IShellItemVerbs::PasteResult & outResult)
        {
            for (size_t i = 0; i < paths.size(); i++)
            {
                std::string  from = TextEncoding::WideToNarrow (paths[i]);

                AssertSucceeded (rig.io.WriteAllBytes (TextEncoding::WideToNarrow (targets[i]), rig.io.files[from]));
                AssertSucceeded (rig.io.Remove (from));
            }

            outResult = { true, paths, targets };
            return S_OK;
        };

        RecycleInMemory (rig, recycled);

        rig.parts->undo.UndoLast();
        rig.verbs->onMoveItemsTo   = nullptr;
        rig.verbs->onRecycleCopies = nullptr;

        return recycled;
    }


    //  The end of a paste, with each file's old name and new name.
    static void  Paste (ExplorerWindowPartsRig & rig, bool isMove, HRESULT hr, const std::vector<std::pair<std::wstring, std::wstring>> & names)
    {
        auto  pending = std::make_unique<ExplorerClipboard::PendingPaste>();



        pending->folder       = L"D:\\Disks";
        pending->hr           = hr;
        pending->pasted.moved = isMove;

        for (const auto & [from, to] : names)
        {
            pending->pasted.sources.push_back (L"C:\\Sends\\" + from);
            pending->pasted.created.push_back (L"D:\\Disks\\" + to);
        }

        rig.parts->clipboard.FinishPaste (std::move (pending));
    }


    //  The files a folder's manifest lists, with commas between them.
    static std::string  ListFiles (ExplorerWindowPartsRig & rig, const std::string & folder)
    {
        std::vector<std::string>  names;
        std::string               list;



        AssertSucceeded (FullSendManifestFile::ListImages (rig.io, folder, names));

        for (const std::string & name : names)
        {
            list += (list.empty() ? "" : ",") + name;
        }

        return list;
    }
};
