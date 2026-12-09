#include "Pch.h"

#include "CassoExplorer/CassoExplorerBrowser.h"
#include "Seams/IShellIcons.h"
#include "Seams/Win32ShellIcons.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RecordingShellIcons
//
//  Records each request and returns one marker image for a path and another
//  for a kind, so a test can tell which request produced the icon on a node or
//  a row.
//
////////////////////////////////////////////////////////////////////////////////

class RecordingShellIcons : public IShellIcons
{
public:
    std::shared_ptr<const DxuiIconImage>  GetForPath (const std::wstring & path, bool isDirectory) override
    {
        paths.push_back (path);
        directoryFlags.push_back (isDirectory);
        return pathIcon;
    }

    std::shared_ptr<const DxuiIconImage>  GetForKind (Kind kind) override
    {
        kinds.push_back (kind);
        return kindIcon;
    }

    std::shared_ptr<const DxuiIconImage>  GetForDiskImage (const std::wstring & path) override
    {
        diskPaths.push_back (path);
        return diskIcon;
    }

    std::shared_ptr<const DxuiIconImage>  GetForTapeImage (const std::wstring & title) override
    {
        tapeTitles.push_back (title);
        return tapeIcon;
    }

    std::vector<std::wstring>             paths;
    std::vector<bool>                     directoryFlags;
    std::vector<Kind>                     kinds;
    std::vector<std::wstring>             diskPaths;
    std::vector<std::wstring>             tapeTitles;
    std::shared_ptr<const DxuiIconImage>  pathIcon = std::make_shared<DxuiIconImage>();
    std::shared_ptr<const DxuiIconImage>  kindIcon = std::make_shared<DxuiIconImage>();
    std::shared_ptr<const DxuiIconImage>  diskIcon = std::make_shared<DxuiIconImage>();
    std::shared_ptr<const DxuiIconImage>  tapeIcon = std::make_shared<DxuiIconImage>();
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShellIconsTests
//
//  A real path gets the shell's icon for that path; anything without a host
//  path (an entry inside an image, This PC, Casso) gets a kind icon. Only the
//  name column has an icon.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoExplorerShellIconsTests)
{
public:

    TEST_METHOD (HostFolderRow_AsksForTheRealPath)
    {
        RecordingShellIcons              icons;
        CatalogRow                       row;
        std::vector<DxuiListView::Cell>  cells;


        row.name = L"GAMES.DSK";
        cells    = BrowserCells::ToCells (row, Location::MakeHostFolder (L"C:\\Disks"), &icons);

        Assert::AreEqual ((size_t) 1, icons.paths.size(), L"One question for one row");
        Assert::AreEqual (BrowserRowPaths::JoinPath (L"C:\\Disks", L"GAMES.DSK"), icons.paths[0],
            L"and it is the file's own path, so a disk image shows what its extension is registered to");
        Assert::IsTrue (cells[0].icon == icons.pathIcon, L"The name column shows it");

        for (size_t c = 1; c < cells.size(); c++)
        {
            Assert::IsFalse ((bool) cells[c].icon, L"and no other column does");
        }
    }


    TEST_METHOD (TypeName_IsTheShellsForTheExtension)
    {
        Win32ShellIcons  icons;
        std::wstring     text   = icons.GetTypeName (L"C:\\nowhere\\a.txt", false);
        std::wstring     upper  = icons.GetTypeName (L"C:\\elsewhere\\B.TXT", false);
        std::wstring     folder = icons.GetTypeName (L"C:\\nowhere\\sub", true);

        //  From the extension and attributes alone, so neither path need exist.
        Assert::IsFalse  (text.empty(),   L"a text file has a type");
        Assert::AreEqual (text, upper,    L"whatever its folder or its extension's case");
        Assert::IsFalse  (folder.empty(), L"and a folder has one");
        Assert::AreNotEqual (text, folder, L"that differs from a file's");
    }


    TEST_METHOD (HostFolderRow_SaysWhetherItIsADirectory)
    {
        RecordingShellIcons  icons;
        CatalogRow           folder;
        CatalogRow           file;
        Location             at = Location::MakeHostFolder (L"C:\\Disks");

        folder.name        = L"SUBDIR";
        folder.isDirectory = true;
        file.name          = L"GAMES.DSK";

        Assert::IsFalse (BrowserCells::ToCells (folder, at, &icons).empty());
        Assert::IsFalse (BrowserCells::ToCells (file,   at, &icons).empty());

        //  Told, so the icons never have to ask the file system which it is.
        Assert::AreEqual ((size_t) 2, icons.directoryFlags.size());
        Assert::IsTrue   (icons.directoryFlags[0], L"A folder says so");
        Assert::IsFalse  (icons.directoryFlags[1], L"and a file says so");
    }


    TEST_METHOD (RowInsideAnImage_GetsAPlainFolderOrFile)
    {
        RecordingShellIcons  icons;
        CatalogRow           folder;
        CatalogRow           file;


        folder.name        = L"UTILS";
        folder.isDirectory = true;
        file.name          = L"HELLO";

        Assert::IsFalse (BrowserCells::ToCells (folder, Location::MakeDiskImage (L"C:\\Disks\\A.po"), &icons).empty());
        Assert::IsFalse (BrowserCells::ToCells (file,   Location::MakeDiskImage (L"C:\\Disks\\A.po"), &icons).empty());

        Assert::IsTrue (icons.paths.empty(), L"An entry inside an image has no path to ask about");
        Assert::AreEqual ((size_t) 2, icons.kinds.size());
        Assert::IsTrue (icons.kinds[0] == IShellIcons::Kind::Folder, L"A directory gets the plain folder");
        Assert::IsTrue (icons.kinds[1] == IShellIcons::Kind::File,   L"and a file the plain file");
    }


    //  The Casso node lists images from several folders, so each image's
    //  picture is found by its file's path. An image in a ZIP isn't a separate
    //  file, so it gets the floppy.
    TEST_METHOD (DiskImageOutsideAHostFolder_AsksForItsPicture)
    {
        RecordingShellIcons  icons;
        CatalogRow           image;
        CatalogRow           zipped;
        Location             at = Location::MakeRoot (TreeModel::kCassoRootId);



        image.name           = L"Sixies.po";
        image.hostPath       = L"C:\\Disks\\Sixies.po";
        image.isDiskImage    = true;
        zipped.name          = L"Games.dsk";
        zipped.containerPath = L"C:\\Disks\\Games.zip|Games.dsk";
        zipped.isDiskImage   = true;

        Assert::IsTrue (BrowserCells::GetRowIcon (image,  at, icons) == icons.diskIcon, L"An image file gets its picture");
        Assert::IsTrue (BrowserCells::GetRowIcon (zipped, at, icons) == icons.kindIcon, L"and an image in a ZIP the floppy");

        Assert::AreEqual ((size_t) 1, icons.diskPaths.size());
        Assert::AreEqual (image.hostPath, icons.diskPaths[0], L"The picture is looked up by the file's path");
        Assert::AreEqual ((size_t) 1, icons.kinds.size());
        Assert::IsTrue (icons.kinds[0] == IShellIcons::Kind::DiskImage);
    }


    //  A tape recording has the cassette in a folder, at the Casso node and
    //  inside a ZIP, titled with its file's name, and no picture is looked up
    //  for it. A disk image beside it gets the floppy.
    TEST_METHOD (TapeRecording_GetsTheCassetteWithItsTitle)
    {
        RecordingShellIcons  icons;
        CatalogRow           tape;
        CatalogRow           zipped;
        CatalogRow           disk;
        Location             folder = Location::MakeHostFolder (L"C:\\Tapes");
        Location             casso  = Location::MakeRoot (TreeModel::kCassoRootId);



        tape.name            = L"Lemonade Stand.WAV";
        tape.hostPath        = L"C:\\Tapes\\Lemonade Stand.WAV";
        tape.isDiskImage     = true;
        zipped.name          = L"Tapes.ogg";
        zipped.containerPath = L"C:\\Tapes\\Tapes.zip|Tapes.ogg";
        zipped.isDiskImage   = true;
        disk.name            = L"Games.dsk";
        disk.containerPath   = L"C:\\Tapes\\Tapes.zip|Games.dsk";
        disk.isDiskImage     = true;

        Assert::IsTrue (BrowserCells::GetRowIcon (tape,   folder, icons) == icons.tapeIcon);
        Assert::IsTrue (BrowserCells::GetRowIcon (tape,   casso,  icons) == icons.tapeIcon);
        Assert::IsTrue (BrowserCells::GetRowIcon (zipped, casso,  icons) == icons.tapeIcon);
        Assert::IsTrue (BrowserCells::GetRowIcon (disk,   casso,  icons) == icons.kindIcon);

        Assert::IsTrue (icons.diskPaths.empty(), L"A recording has no screen picture to look up");
        Assert::AreEqual ((size_t) 3, icons.tapeTitles.size());
        Assert::AreEqual (std::wstring (L"Lemonade Stand"), icons.tapeTitles[0], L"In a folder, the title is the name less its extension");
        Assert::AreEqual (std::wstring (L"Lemonade Stand"), icons.tapeTitles[1], L"at the Casso node");
        Assert::AreEqual (std::wstring (L"Tapes"),          icons.tapeTitles[2], L"and inside a ZIP");
        Assert::AreEqual ((size_t) 1, icons.kinds.size());
        Assert::IsTrue (icons.kinds[0] == IShellIcons::Kind::DiskImage, L"while a disk image has the floppy");
    }


    //  An open recording's address bar and tree node have the cassette too.
    TEST_METHOD (OpenTapeRecording_AddressAndNodeGetTheCassette)
    {
        RecordingShellIcons  icons;
        TreeNode             node;
        Location             tape = Location::MakeDiskImage (L"C:\\Tapes\\Lemonade Stand.wav");
        Location             disk = Location::MakeDiskImage (L"C:\\Disks\\Games.wav.dsk");
        DxuiTreeNode         out;



        node.kind     = TreeNode::Kind::DiskImage;
        node.location = tape;
        out           = BrowserCells::ToTreeNode (node, &icons);

        Assert::IsTrue ((bool) BrowserCells::GetLocationIcon (tape, icons));
        Assert::IsTrue ((bool) BrowserCells::GetLocationIcon (disk, icons));

        Assert::AreEqual ((size_t) 3, icons.kinds.size());
        Assert::IsTrue (icons.kinds[0] == IShellIcons::Kind::TapeImage, L"The tree node");
        Assert::IsTrue (icons.kinds[1] == IShellIcons::Kind::TapeImage, L"the address bar");
        Assert::IsTrue (icons.kinds[2] == IShellIcons::Kind::DiskImage, L"and only the last extension counts");
    }


    TEST_METHOD (TreeNodes_MapByKind)
    {
        RecordingShellIcons  icons;
        TreeNode             casso;
        TreeNode             thisPc;
        TreeNode             inner;
        TreeNode             drive;
        DxuiTreeNode         out;


        casso.kind     = TreeNode::Kind::CassoRoot;
        thisPc.kind    = TreeNode::Kind::ThisPcRoot;
        inner.kind     = TreeNode::Kind::DiskDirectory;
        drive.kind     = TreeNode::Kind::Drive;
        drive.location = Location::MakeHostFolder (L"C:\\");

        out = BrowserCells::ToTreeNode (casso,  &icons);
        out = BrowserCells::ToTreeNode (thisPc, &icons);
        out = BrowserCells::ToTreeNode (inner,  &icons);
        out = BrowserCells::ToTreeNode (drive,  &icons);

        Assert::AreEqual ((size_t) 3, icons.kinds.size());
        Assert::IsTrue (icons.kinds[0] == IShellIcons::Kind::Casso,  L"Casso's node gets the emulator's own icon");
        Assert::IsTrue (icons.kinds[1] == IShellIcons::Kind::ThisPc, L"This PC gets the shell's This PC");
        Assert::IsTrue (icons.kinds[2] == IShellIcons::Kind::Folder, L"a directory inside an image the plain folder");

        Assert::AreEqual ((size_t) 1, icons.paths.size());
        Assert::AreEqual (std::wstring (L"C:\\"), icons.paths[0], L"and a drive its own, by path");
        Assert::IsTrue (out.icon == icons.pathIcon, L"The node holds what came back");
    }


    TEST_METHOD (NoProvider_NoIcons)
    {
        CatalogRow    row;
        TreeNode      node;


        row.name  = L"GAMES.DSK";
        node.kind = TreeNode::Kind::CassoRoot;

        Assert::IsFalse ((bool) BrowserCells::ToCells (row)[0].icon,
            L"A caller that asks for no icons, as every existing one does, gets none");
        Assert::IsFalse ((bool) BrowserCells::ToTreeNode (node).icon);
    }
};
