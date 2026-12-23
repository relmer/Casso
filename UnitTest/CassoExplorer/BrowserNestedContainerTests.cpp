#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/PartitionCard.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "Devices/Disk/Archives/ArchiveVolume.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/ProDosVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserNestedContainerTests
//
//  A file on a disk image that is itself an archive, opened in place in the
//  browser through a container path. Both are built in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BrowserNestedContainerTests)
{
public:

    static constexpr uint32_t         kDiskBlocks   = 1600;
    static constexpr Byte             kArchiveType  = 0xE0;       // LBR, whose aux type $8002 is a ShrinkIt archive
    static constexpr Word             kShrinkItAux  = 0x8002;
    static constexpr const wchar_t *  kImagePath    = L"C:\\Disks\\p.po";
    static constexpr const char *     kImageName    = "C:\\Disks\\p.po";



    //  A ShrinkIt archive of one text file, README.
    static std::vector<Byte> MakeArchive()
    {
        NuFxArchive        archive;
        NuFxRecord         record;
        std::vector<Byte>  bytes;



        record.fileType = ProDosVolume::kTypeText;
        record.threads.push_back (NuFxArchive::MakeFilenameThread ("README"));
        record.threads.push_back (NuFxArchive::MakeDataThread (NuFxThread::kKindDataFork, std::vector<Byte> (2000, 'A')));

        archive.records.push_back (record);
        archive.Build (bytes);

        return bytes;
    }



    static int FindRow (const CassoExplorerBrowser & browser, const wchar_t * name)
    {
        const std::vector<CatalogRow>  & rows  = browser.GetRows();
        auto                             found = std::ranges::find (rows, std::wstring (name), &CatalogRow::name);



        Assert::IsTrue (found != rows.end(), name);

        return (int) (found - rows.begin());
    }



    //  The archive's file on the image has no extension.
    TEST_METHOD (OpenRow_AnArchiveOnAnImage_OpensInPlace)
    {
        InMemoryFileSystem    fs;
        FakeDiskFileIo        io;
        ContainerDiskFileIo   nested  { io };
        CassoExplorerBrowser  browser { fs, nested };
        std::vector<Byte>     image   = PartitionCard::MakeProDos (kDiskBlocks, "NESTED");
        std::vector<Byte>     edited;
        FilePayload           payload;
        Location              target;
        int                   row     = 0;



        payload.bytes      = MakeArchive();
        payload.type       = kArchiveType;
        payload.auxType    = kShrinkItAux;
        payload.hasAuxType = true;
        AssertSucceeded (ProDosVolume (image).Write (FilePath::Parse ("NOTES"), payload, edited));

        AssertSucceeded (fs.WriteAllText (kImagePath, std::string (edited.begin(), edited.end())));
        io.stamps[kImageName] = FileStamp { edited.size(), 100 };
        io.files[kImageName]  = std::move (edited);

        browser.GetNavigator().NavigateToLocation (Location::MakeDiskImage (kImagePath));
        row = FindRow (browser, L"NOTES");

        Assert::IsTrue   (BrowserRowPaths::TryGetRowLocation (browser.GetRowListing(), row, target));
        Assert::AreEqual (std::wstring (L"C:\\Disks\\p.po|NOTES"), target.path);
        Assert::IsTrue   (browser.OpenRow (row));
        Assert::IsTrue   (FindRow (browser, L"README") >= 0, L"the archive's file is listed");
    }
};
