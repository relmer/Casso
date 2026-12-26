#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeCardHost.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoLink/FullSend/FullSendManifestFile.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Partitions/PhysicalCardFileIo.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestTransferTests
//
//  Images moved or copied from one Full Send folder to another, in both
//  folders' manifests, and a raw capture's reads file with it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FullSendManifestTransferTests)
{
public:

    TEST_METHOD (NoteTransfer_OfAMove_MovesTheRowToANewHiddenManifest)
    {
        FakeDiskFileIo    io;
        FullSendManifest  from;
        FullSendManifest  to;



        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a'), MakeRow (2, "0002.dsk", 'b') });

        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "0002.dsk", "0002.dsk" } }, true));

        from = ReadManifest (io, kFrom);
        to   = ReadManifest (io, kTo);

        Assert::AreEqual ((size_t) 1, from.GetRows().size(), L"The moved row is removed from the first manifest");
        Assert::AreEqual (std::string ("0001.dsk"), from.GetRows()[0].file);
        Assert::AreEqual ((size_t) 1, to.GetRows().size(), L"and is in the second");
        Assert::AreEqual (std::string ("0002.dsk"), to.GetRows()[0].file);
        Assert::AreEqual (2, (int) to.GetRows()[0].sequence);
        Assert::AreEqual (std::string (64, 'b'), to.GetRows()[0].hash);
        Assert::IsTrue   (io.hiddenFiles[ManifestPath (kTo)], L"The new manifest is hidden");
    }


    //  Through the file I/O that Casso Explorer's browser uses, which reads
    //  containers and storage cards as well as folders.
    TEST_METHOD (NoteTransfer_ThroughCassoExplorersFileIo_HidesOnlyANewManifest)
    {
        FakeDiskFileIo       io;
        FakeCardHost         host;
        PhysicalCards        cards   (host);
        PhysicalCardFileIo   cardIo  (io, cards);
        ContainerDiskFileIo  browser (cardIo);
        bool                 isFirstCreated  = false;
        bool                 isSecondCreated = true;



        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a'), MakeRow (2, "0002.dsk", 'b') });

        AssertSucceeded (FullSendManifestFile::NoteTransfer (browser, kFrom, kTo, { { "0001.dsk", "0001.dsk" } }, true, &isFirstCreated));

        Assert::IsTrue   (isFirstCreated);
        Assert::IsTrue   (io.hiddenFiles[ManifestPath (kTo)], L"The new manifest is hidden");
        Assert::AreEqual ((size_t) 1, io.setHiddenPaths.size());
        Assert::AreEqual (ManifestPath (kTo), io.setHiddenPaths[0]);

        io.hiddenFiles[ManifestPath (kTo)] = false;
        AssertSucceeded (FullSendManifestFile::NoteTransfer (browser, kFrom, kTo, { { "0002.dsk", "0002.dsk" } }, true, &isSecondCreated));

        Assert::IsFalse  (isSecondCreated);
        Assert::AreEqual ((size_t) 2, ReadManifest (io, kTo).GetRows().size());
        Assert::IsFalse  (io.hiddenFiles[ManifestPath (kTo)], L"One the user made visible stays visible");
        Assert::AreEqual ((size_t) 1, io.setHiddenPaths.size(), L"Only a new manifest is hidden");
    }


    TEST_METHOD (NoteTransfer_OfACopy_KeepsTheSourceRow)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  before;



        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a') });
        before = io.files[ManifestPath (kFrom)];

        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "0001.dsk", "0001 (2).dsk" } }, false));

        Assert::IsTrue   (io.files[ManifestPath (kFrom)] == before);
        Assert::AreEqual (std::string ("0001 (2).dsk"), ReadManifest (io, kTo).GetRows()[0].file, L"The row has the name the file ended with");
    }


    TEST_METHOD (NoteTransfer_OfAnImageWithNoRow_CreatesNoManifest)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  before;



        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "other.dsk", "other.dsk" } }, true));
        Assert::IsFalse (io.Exists (ManifestPath (kFrom)));
        Assert::IsFalse (io.Exists (ManifestPath (kTo)));

        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a') });
        before = io.files[ManifestPath (kFrom)];

        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "other.dsk", "other.dsk" } }, true));
        Assert::IsTrue  (io.files[ManifestPath (kFrom)] == before);
        Assert::IsFalse (io.Exists (ManifestPath (kTo)));
    }


    //  A replaced or deleted file's row stays, under a name no file has.
    TEST_METHOD (NoteTransfer_ToANameAnotherDisksRowHas_KeepsBothRows)
    {
        FakeDiskFileIo    io;
        FullSendManifest  to;



        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a') });
        WriteManifest (io, kTo,   { MakeRow (1, "0001.dsk", 'b') });
        io.files[std::string (kTo) + "\\0001.dsk"]     = { 1 };
        io.files[std::string (kTo) + "\\0001 (2).dsk"] = { 2 };

        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "0001.dsk", "0001.dsk" } }, true));

        to = ReadManifest (io, kTo);
        Assert::AreEqual ((size_t) 2, to.GetRows().size());
        Assert::AreEqual (std::string ("0001 (3).dsk"), to.GetRows()[0].file, L"The row there already has a free name");
        Assert::AreEqual (std::string (64, 'b'), to.GetRows()[0].hash);
        Assert::AreEqual (std::string ("0001.dsk"), to.GetRows()[1].file);
        Assert::AreEqual (std::string (64, 'a'), to.GetRows()[1].hash);
        Assert::AreEqual (2, (int) to.GetRows()[1].sequence, L"A sequence in use is replaced by the next one");
    }


    TEST_METHOD (NoteTransfer_Twice_AddsOneRow)
    {
        FakeDiskFileIo  io;



        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a') });

        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "0001.dsk", "0001.dsk" } }, false));
        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "0001.dsk", "0001.dsk" } }, true));

        Assert::AreEqual ((size_t) 1, ReadManifest (io, kTo).GetRows().size());
        Assert::IsTrue   (ReadManifest (io, kFrom).GetRows().empty());
    }


    //  A copy beside its original is a duplicate of it.
    TEST_METHOD (NoteTransfer_InTheSameFolder_AddsADuplicate)
    {
        FakeDiskFileIo    io;
        FullSendManifest  manifest;
        FullSendRow       repeat   = MakeRow (2, "", 'a');



        repeat.status      = FullSendManifest::kStatusDuplicate;
        repeat.duplicateOf = "0001.dsk";
        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a'), repeat });
        io.files[std::string (kFrom) + "\\0001.dsk"] = { 1 };

        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kFrom, { { "0001.dsk", "0001 - Copy.dsk" } }, false));

        manifest = ReadManifest (io, kFrom);
        Assert::AreEqual ((size_t) 3, manifest.GetRows().size());
        Assert::AreEqual (std::string ("0001 - Copy.dsk"), manifest.GetRows()[2].file);
        Assert::AreEqual (std::string ("0001.dsk"), manifest.GetRows()[2].duplicateOf);
    }


    //  A duplicate moved without the image it repeats isn't a duplicate there.
    TEST_METHOD (NoteTransfer_OfADuplicateAlone_ClearsItsDuplicateOf)
    {
        FakeDiskFileIo    io;
        FullSendManifest  to;
        FullSendRow       repeat = MakeRow (2, "0002.dsk", 'a');



        repeat.status      = FullSendManifest::kStatusDuplicate;
        repeat.duplicateOf = "0001.dsk";
        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a'), repeat });

        AssertSucceeded (FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "0002.dsk", "0002.dsk" } }, true));

        to = ReadManifest (io, kTo);
        Assert::AreEqual (std::string(), to.GetRows()[0].duplicateOf);
        Assert::AreEqual (std::string (FullSendManifest::kStatusSent), std::string (to.GetRows()[0].status));
        Assert::AreEqual ((size_t) 1, ReadManifest (io, kFrom).GetRows().size());
    }


    //  With no row written at the destination, the source's stays.
    TEST_METHOD (NoteTransfer_ThatCannotWriteTheDestination_KeepsTheSourceRow)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  before;
        std::vector<Byte>  damaged = { 'n', 'o' };
        HRESULT            hr      = S_OK;



        WriteManifest (io, kFrom, { MakeRow (1, "0001.dsk", 'a') });
        before = io.files[ManifestPath (kFrom)];
        io.files[ManifestPath (kTo)] = damaged;

        hr = FullSendManifestFile::NoteTransfer (io, kFrom, kTo, { { "0001.dsk", "0001.dsk" } }, true);

        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (io.files[ManifestPath (kFrom)] == before);
        Assert::IsTrue (io.files[ManifestPath (kTo)] == damaged);
    }


    //  A file can't be renamed to another drive, so its reads are copied.
    TEST_METHOD (TransferReads_OfAMoveToAnotherDrive_CopiesAndRemovesThem)
    {
        FakeDiskFileIo  io;
        std::string     moved;



        io.files["C:\\Sends\\0001.reads"] = { 1, 2 };
        io.failNextRename = true;

        AssertSucceeded (FullSendManifestFile::TransferReads (io, "C:\\Sends\\0001.reads", "D:\\Disks\\0001.woz", true, moved));

        Assert::AreEqual (std::string ("D:\\Disks\\0001.reads"), moved);
        Assert::IsFalse  (io.Exists ("C:\\Sends\\0001.reads"));
        Assert::IsTrue   (io.files["D:\\Disks\\0001.reads"] == std::vector<Byte> { 1, 2 });
    }


    TEST_METHOD (TransferReads_ToANameOtherReadsHave_MovesThoseAside)
    {
        FakeDiskFileIo  io;
        std::string     copied;



        io.files["C:\\Sends\\0001.reads"] = { 1 };
        io.files["D:\\Disks\\0001.reads"] = { 2 };

        AssertSucceeded (FullSendManifestFile::TransferReads (io, "C:\\Sends\\0001.reads", "D:\\Disks\\0001.woz", false, copied));

        Assert::IsTrue (io.files["C:\\Sends\\0001.reads"]     == std::vector<Byte> { 1 });
        Assert::IsTrue (io.files["D:\\Disks\\0001.reads"]     == std::vector<Byte> { 1 });
        Assert::IsTrue (io.files["D:\\Disks\\0001 (2).reads"] == std::vector<Byte> { 2 }, L"The reads there already are not overwritten");
    }


private:
    static constexpr const char  * kFrom = "C:\\Sends";
    static constexpr const char  * kTo   = "D:\\Disks";


    static std::string  ManifestPath (const std::string & folder)
    {
        return folder + "\\" + FullSendManifest::kFileName;
    }


    static FullSendRow  MakeRow (int sequence, const std::string & file, char hash)
    {
        FullSendRow  row;



        row.sequence    = sequence;
        row.file        = file;
        row.fingerprint = std::string (64, hash);
        row.hash        = std::string (64, hash);
        row.time        = "2026-11-08T10:00:00";
        row.status      = FullSendManifest::kStatusSent;

        return row;
    }


    static void  WriteManifest (FakeDiskFileIo & io, const std::string & folder, const std::vector<FullSendRow> & rows)
    {
        FullSendManifest  manifest;



        for (const FullSendRow & row : rows)
        {
            manifest.Add (row);
        }

        AssertSucceeded (io.WriteAllBytes (ManifestPath (folder), manifest.Format()));
    }


    static FullSendManifest  ReadManifest (FakeDiskFileIo & io, const std::string & folder)
    {
        FullSendManifest  manifest;



        AssertSucceeded (manifest.Parse (io.files[ManifestPath (folder)]));
        return manifest;
    }
};
