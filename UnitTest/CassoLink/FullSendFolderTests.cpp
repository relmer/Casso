#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendFolder.h"
#include "CassoLink/Session/CassoLinkDiskTransfer.h"
#include "FullSendTestDisks.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace FullSendTestDisks;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendFolderTests
//
//  FullSendFolder over an in-memory folder: the images it writes, the
//  renamed images it finds, and its manifest.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FullSendFolderTests)
{
public:

    static constexpr const char * kFolder = "C:\\Box";

    static FullSendRow  MakeRow (int sequence, const std::string & file, const Image & sectors)
    {
        FullSendRow  row;

        row.sequence = sequence;
        row.file     = file;
        Assert::AreEqual (S_OK, FullSendDisk::ComputeHash (sectors, row.hash));

        return row;
    }

    TEST_METHOD (AnImage_BesideAFileWithItsTitle_TakesTheNextNumber)
    {
        FakeDiskFileIo  io;
        FullSendFolder  folder (io, kFolder, "");
        FullSendImage   image;
        std::string     file;

        io.files["C:\\Box\\0001.dsk"] = { 1, 2, 3 };
        image.sectors                 = Other (1);

        Assert::AreEqual (S_OK, folder.WriteImage ("0001", image, true, file));

        Assert::AreEqual (std::string ("0001 (2).dsk"), file);
        Assert::IsTrue (io.files["C:\\Box\\0001.dsk"] == Image ({ 1, 2, 3 }));
        Assert::IsTrue (io.files["C:\\Box\\0001 (2).dsk"] == Other (1));
    }

    TEST_METHOD (ARawCapture_IsAWoz_WithItsReadsBesideIt_AndNoList)
    {
        FakeDiskFileIo  io;
        FullSendFolder  folder (io, kFolder, ".dsk");
        FullSendImage   image;
        std::string     file;

        image.sectors    = Other (1);
        image.unreadable = { { 3, 4 } };
        image.raw        = { 'W', 'O', 'Z', '2', 0xFF, 0x0A, 0x0D, 0x0A };
        image.reads      = { 7, 8, 9 };

        Assert::AreEqual (S_OK, folder.WriteImage ("0002", image, true, file));

        Assert::AreEqual (std::string ("0002.woz"), file);
        Assert::IsTrue (io.files["C:\\Box\\0002.woz"] == image.raw);
        Assert::IsTrue (io.files["C:\\Box\\0002.reads"] == image.reads);
        Assert::IsFalse (io.files.contains (CassoLinkDiskTransfer::GetUnreadableListPath ("C:\\Box\\0002.woz")));
    }

    TEST_METHOD (ACaptureLeftOut_WritesTheSectors_WithTheirList)
    {
        FakeDiskFileIo  io;
        FullSendFolder  folder (io, kFolder, ".dsk");
        FullSendImage   image;
        std::string     file;

        image.sectors    = Other (1);
        image.unreadable = { { 3, 4 } };
        image.raw        = { 'W', 'O', 'Z', '2', 0xFF, 0x0A, 0x0D, 0x0A };
        image.reads      = { 7, 8, 9 };

        Assert::AreEqual (S_OK, folder.WriteImage ("0003", image, false, file));

        Assert::AreEqual (std::string ("0003.dsk"), file);
        Assert::IsTrue (io.files["C:\\Box\\0003.dsk"] == Other (1));
        Assert::IsTrue (io.files.contains (CassoLinkDiskTransfer::GetUnreadableListPath ("C:\\Box\\0003.dsk")));
        Assert::IsFalse (io.files.contains ("C:\\Box\\0003.dsk.reads"));
    }

    TEST_METHOD (AWriteProtectedDisksSectorImage_IsReadOnly)
    {
        FakeDiskFileIo  io;
        FullSendFolder  folder (io, kFolder, ".dsk");
        FullSendImage   image;
        std::string     file;

        image.sectors        = Other (1);
        image.writeProtected = true;

        Assert::AreEqual (S_OK, folder.WriteImage ("0004", image, true, file));

        Assert::IsTrue (io.readOnlyFiles["C:\\Box\\0004.dsk"]);
    }

    TEST_METHOD (ARenamedImage_IsFoundByItsHash_AndItsDuplicatesFollowIt)
    {
        FakeDiskFileIo           io;
        FullSendFolder           folder (io, kFolder, "");
        FullSendRow              first = MakeRow (1, "0001.dsk", Other (1));
        FullSendRow              copy  = MakeRow (2, "0002.dsk", Other (1));
        FullSendFolder::Renames  renames;

        copy.duplicateOf = "0001.dsk";

        folder.GetManifest().Add (first);
        folder.GetManifest().Add (copy);

        io.files["C:\\Box\\0002.dsk"]    = Other (1);
        io.files["C:\\Box\\Renamed.dsk"] = Other (1);

        Assert::AreEqual (S_OK, folder.FindMovedImages ([] (const FullSendRow &) { return true; }, renames));

        Assert::AreEqual (size_t (1), renames.size());
        Assert::AreEqual (std::string ("0001.dsk"),    renames[0].first);
        Assert::AreEqual (std::string ("Renamed.dsk"), renames[0].second);
        Assert::AreEqual (std::string ("Renamed.dsk"), folder.GetManifest().GetRows()[0].file);
        Assert::AreEqual (std::string ("Renamed.dsk"), folder.GetManifest().GetRows()[1].duplicateOf);
        Assert::IsFalse (io.files.contains ("C:\\Box\\manifest.fullsend"), L"the manifest is written by the caller");
        Assert::IsNotNull (folder.FindWithImage ([] (const FullSendRow & row) { return row.sequence == 1; }));
    }

    //  A folder from before the fingerprint had CP/M's directory track.
    TEST_METHOD (Load_AnOlderManifest_ComputesItsFingerprintsAgain_Once)
    {
        FakeDiskFileIo    io;
        FullSendFolder    folder (io, kFolder, "");
        FullSendFolder    again  (io, kFolder, "");
        FullSendManifest  manifest;
        FullSendManifest  written;
        FullSendRow       row     = SentRow (1, "0001.dsk", Other (1));
        std::string       current = row.fingerprint;
        int               reads   = 0;

        row.fingerprint = std::string (64, 'c');
        manifest.Add (row);

        io.files["C:\\Box\\0001.dsk"]          = Other (1);
        io.files["C:\\Box\\manifest.fullsend"] = FormatWithoutVersion (manifest);

        Assert::AreEqual (S_OK, folder.Load());
        Assert::AreEqual (current, folder.GetManifest().GetRows()[0].fingerprint);

        AssertSucceeded (written.Parse (io.files["C:\\Box\\manifest.fullsend"]));
        Assert::AreEqual (current, written.GetRows()[0].fingerprint);
        Assert::IsTrue (written.HasCurrentFingerprints());

        reads = io.wholeReads;

        Assert::AreEqual (S_OK, again.Load());
        Assert::AreEqual (reads + 1, io.wholeReads, L"only the manifest is read the next time");
    }

    TEST_METHOD (Load_AnOlderManifest_LeavesARowWhoseImageCannotGiveItsFingerprint)
    {
        FakeDiskFileIo    io;
        FullSendFolder    folder (io, kFolder, "");
        FullSendManifest  manifest;
        FullSendRow       edited  = SentRow (1, "0001.dsk", Other (1));
        FullSendRow       raw     = SentRow (2, "0002.woz", Other (2));
        FullSendRow       damaged = SentRow (3, "0003.dsk", Other (3));
        FullSendRow       missing = SentRow (4, "0004.dsk", Other (4));

        damaged.unreadable = 1;

        for (FullSendRow * row : { &edited, &raw, &damaged, &missing })
        {
            row->fingerprint = std::string (64, 'c');
            manifest.Add (*row);
        }

        io.files["C:\\Box\\0001.dsk"]          = Other (9);
        io.files["C:\\Box\\0002.woz"]          = Other (2);
        io.files["C:\\Box\\0003.dsk"]          = Other (3);
        io.files["C:\\Box\\manifest.fullsend"] = FormatWithoutVersion (manifest);

        Assert::AreEqual (S_OK, folder.Load());

        for (const FullSendRow & row : folder.GetManifest().GetRows())
        {
            Assert::AreEqual (std::string (64, 'c'), row.fingerprint);
        }
    }

    TEST_METHOD (MakeDiskMatch_ADuplicateWithNoFile_MatchesTheImageItRepeats)
    {
        FakeDiskFileIo  io;
        FullSendFolder  folder (io, kFolder, "");
        FullSendRow     copy = Row (3, "", 'd');

        copy.duplicateOf = "0002.dsk";

        folder.GetManifest().Add (Row (1, "0001.dsk", 'a'));
        folder.GetManifest().Add (Row (2, "0002.dsk", 'c'));
        folder.GetManifest().Add (copy);

        io.files["C:\\Box\\0001.dsk"] = Other (1);

        Assert::IsNull (folder.FindWithImage (folder.MakeDiskMatch (std::string (64, 'd'))), L"its image isn't in the folder");

        io.files["C:\\Box\\0002.dsk"] = Other (2);

        const FullSendRow * match = folder.FindWithImage (folder.MakeDiskMatch (std::string (64, 'd')));

        Assert::IsNotNull (match);
        Assert::AreEqual (2, match->sequence);
        Assert::IsNull (folder.FindWithImage (folder.MakeDiskMatch (std::string (64, 'e'))));
    }

    TEST_METHOD (AManifestThatDoesNotParse_LeavesTheRowsInMemory_AndDamagesTheFolder)
    {
        FakeDiskFileIo  io;
        FullSendFolder  folder (io, kFolder, "");
        HRESULT         hr     = S_OK;

        folder.GetManifest().Add (Row (1, "0001.dsk"));
        Assert::AreEqual (S_OK, folder.WriteManifest());
        Assert::AreEqual (S_OK, folder.Reload());
        Assert::IsFalse (folder.IsDamaged());

        io.files["C:\\Box\\manifest.fullsend"] = { 'x' };

        hr = folder.Reload();

        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (folder.IsDamaged());
        Assert::AreEqual (size_t (1), folder.GetManifest().GetRows().size());
    }

    //  Casso Explorer recycles the manifest with its last row.
    TEST_METHOD (AManifestRemovedSinceTheLastWrite_HasNoRows_AndIsWrittenAgainHidden)
    {
        FakeDiskFileIo  io;
        FullSendFolder  folder (io, kFolder, "");

        folder.GetManifest().Add (Row (1, "0001.dsk"));
        Assert::AreEqual (S_OK, folder.WriteManifest());
        Assert::AreEqual (S_OK, io.Remove ("C:\\Box\\manifest.fullsend"));

        Assert::AreEqual (S_OK, folder.Reload());
        Assert::IsTrue (folder.GetManifest().GetRows().empty());
        Assert::IsFalse (folder.IsDamaged());

        io.hiddenFiles.clear();
        folder.GetManifest().Add (Row (2, "0002.dsk"));
        Assert::AreEqual (S_OK, folder.WriteManifest());
        Assert::AreEqual (S_OK, folder.Reload());
        Assert::AreEqual (size_t (1), folder.GetManifest().GetRows().size());
        Assert::IsTrue (io.hiddenFiles["C:\\Box\\manifest.fullsend"]);
    }

    TEST_METHOD (AFolder_HasOneLock_InAnyCase)
    {
        Assert::IsTrue (&FullSendFolder::GetLock ("C:\\Box") == &FullSendFolder::GetLock ("c:\\BOX"));
        Assert::IsTrue (&FullSendFolder::GetLock ("C:\\Box") != &FullSendFolder::GetLock ("C:\\Other"));
    }
};
