#include "Pch.h"

#include "CassoExplorer/Model/ExplorerWalkthroughTopics.h"





using Step = ExplorerWalkthroughTopics::Step;



static const Step  s_kGeneralSteps[] =
{
    { ExplorerArea::Tabs, L"Tabs",
      L"Open a different folder in each tab. Press Ctrl+T for a new tab and Ctrl+W to close one.\n\n"
      L"Drag a tab away from the tab strip to open it in a new window." },

    { ExplorerArea::AddressBar, L"The address bar",
      L"The path of the folder in this tab. Click a part of it to go there, or the arrow after a part for the folders in it. "
      L"Click past the end to type a path.\n\n"
      L"Inside a disk image, the path goes on into the disk and its folders." },

    { ExplorerArea::Search, L"Search",
      L"Search looks in this folder and every folder below it, and inside the disk images and archives in them.\n\n"
      L"Words match file names or text within files. A pattern such as *.dsk or *dos* matches file names only. You can "
      L"also use Windows' Advanced Query Syntax, the syntax of File Explorer's search box." },

    { ExplorerArea::CassoNode, L"The Casso node",
      L"A virtual folder containing disk and tape images in the folders Casso has used, most recently used first.\n\n"
      L"When Casso opens a disk or tape image, its folder is automatically added to the list of folders Casso tracks here. "
      L"Under it are the stock disks Casso downloads, the demo disks that come with Casso, and Sample disks: a few disks to "
      L"open while you follow these walkthroughs." },

    { ExplorerArea::CassoLinkNode, L"The CassoLink node",
      L"Apple computers connected to this PC are listed here. Open one to see its drives.\n\n"
      L"Choose Add a CassoLink connection to set one up. The CassoLink walkthrough, in Help > Walkthroughs, covers the rest." },

    { ExplorerArea::PreviewPane, L"The preview pane",
      L"Shows the contents of the selected file.\n\n"
      L"For disk images, shows the thumbnail image, a platter or block map preview, and the disk's catalog. It can also show "
      L"you the contents of Apple files whether in a disk image or copied onto the PC, as well as other types of files on the PC. "
      L"Try it with disk images, Applesoft BASIC files, assembly source files, and more." },

    { ExplorerArea::StatusBar, L"The status bar",
      L"The number of items in the folder and how many are selected, and the free space on a disk image. While CassoLink copies a "
      L"disk, its progress shows here too." },

    { ExplorerArea::None, L"Disk images open like folders",
      L"Double-click a disk image to open it. DOS 3.3, ProDOS, DOS 3.2, Pascal, CP/M, SOS, and HFS disks open like folders. "
      L"So do ShrinkIt, Binary II, and ZIP archives. Archives within disk images? Disk images within archives? "
      L"No problem, those open fine too.\n\n"
      L"To see one, open Sample disks under the Casso node, then Samples.zip." },

    { ExplorerArea::None, L"Search inside disks",
      L"Search a folder of disk images for a file name or for text, and the results list the files on the disks that match, "
      L"even on disks inside archives.\n\n"
      L"In Sample disks, search for cassowary." },

    { ExplorerArea::None, L"Drag files in and out",
      L"Copy, rename, and delete files as in File Explorer. Drag a file from one disk to another, or out to any folder on your PC, "
      L"and Casso Explorer automatically does the correct conversion. Copying files from the PC to an Apple computer or disk image does "
      L"the reverse." },

    { ExplorerArea::DiskMenu, L"Insert or boot in Casso",
      L"Right-click a disk image and choose Open in Casso to boot it in a new Casso, or insert it into an already-running Casso." },

    { ExplorerArea::FolderMenu, L"Find duplicates",
      L"Right-click a folder and choose Find duplicates to search for extra copies of disks and files that might be wasting space "
      L"on your PC. Disk list, on the same menu, lists every disk image in the folder with its file system and volume name." },

    { ExplorerArea::InspectorPreview, L"The Disk Inspector",
      L"Select a disk image and click its picture in the preview pane to open the Disk Inspector. The Inspect / repair button on "
      L"the command bar opens it too. The Disk Inspector draws the disk track by track and sector by sector, lists every problem "
      L"on it, and offers to repair the ones it can. Block-based images, such as 3.5-inch or hard disk images, open in the Block "
      L"Inspector.\n\n"
      L"Try it on Disk Inspector Sampler.woz in Sample disks." },
};



static const Step  s_kDiskImageSteps[] =
{
    { ExplorerArea::None, L"Inside a disk image",
      L"The list shows the disk's files with their Apple types, sizes, and load addresses. A folder on a ProDOS disk opens like any "
      L"folder.\n\n"
      L"Click Back, or a part of the address bar, to go back out of the disk." },

    { ExplorerArea::PreviewPane, L"Previewing a file",
      L"Select a file to see it as it appeared on an Apple II. Right-click the preview for its options, such as the monitor a "
      L"picture appears on or the type the file is read as." },

    { ExplorerArea::None, L"Copying files out",
      L"Drag files to another disk, or to a folder in Windows. Casso Explorer automatically converts them as needed: BASIC as a "
      L"listing, Apple text as ASCII text, pictures as PNG files, etc.\n\n"
      L"Choose Copy to folder with options, on the right-click menu, to pick the conversion." },

    { ExplorerArea::Search, L"Searching a disk",
      L"Type in the search box to search this disk and the folders on it." },
};



static const Step  s_kPreviewSteps[] =
{
    { ExplorerArea::PreviewFile, L"The preview pane",
      L"Shows the contents of the selected file. It can show you the contents of Apple files whether in a disk image or copied "
      L"onto the PC, as well as other types of files on the PC. Try it with Applesoft BASIC files, assembly source files, and "
      L"more." },

    { ExplorerArea::PreviewPane, L"A disk image's preview",
      L"For disk images, shows the thumbnail image, a platter or block map preview, and the disk's catalog." },
};



static const Step  s_kSearchSteps[] =
{
    { ExplorerArea::Search, L"Searching",
      L"Search looks in this folder and every folder below it, and inside the disk images and archives in them. Each result "
      L"shows the disk the file is on." },

    { ExplorerArea::Search, L"File names or text",
      L"Words match file names or text within files, such as a line of a BASIC program. A pattern such as *.dsk or *dos* "
      L"matches file names only. Put a phrase in quotes to match it exactly." },

    { ExplorerArea::Search, L"Windows search syntax",
      L"You can also use Windows' Advanced Query Syntax, the syntax of File Explorer's search box, such as ultima OR wizardry "
      L"or size:>100KB.\n\n"
      L"Hover over the search box and choose Learn more about search for the full syntax." },
};



static const Step  s_kCassoLinkSteps[] =
{
    { ExplorerArea::CassoLinkNode, L"CassoLink",
      L"CassoLink connects Apple computers to this PC. Each connected computer is listed here. Open one to see its drives, and "
      L"copy files and whole disks to or from them." },

    { ExplorerArea::None, L"Connecting the computer",
      L"Connect an Apple computer with a null-modem serial cable, a serial Wi-Fi modem, or an Uthernet II on your network. You can also use "
      L"audio cables to the cassette port. Choose Get started under CassoLink, check off what you have, and follow the steps." },

    { ExplorerArea::None, L"Starting CassoLink on the computer",
      L"Boot the CassoLink disk on the computer. If you don't have a CassoLink disk yet, choose Get started under CassoLink to make "
      L"one." },

    { ExplorerArea::LinkDrives, L"The computer's drives",
      L"Open a drive to see its disk's catalog, and drag files to and from it. To copy the whole disk to this PC, right-click "
      L"the drive and choose Create image." },

    { ExplorerArea::None, L"Full Send",
      L"From CassoLink on the computer, use Full Send to copy a stack of floppies to the PC. Just keep feeding in new disks as it "
      L"finishes each one. Each disk arrives in the Full Send folder under CassoLink. Casso Explorer boots each one to check the "
      L"copy and captures its thumbnail." },

    { ExplorerArea::None, L"The CassoLink ProDOS virtual drive disk",
      L"Boot the CassoLink ProDOS virtual drive disk on the computer, and two disk images on this PC appear there as ProDOS "
      L"drives, read and written over the CassoLink connection. Choose the two images in the connection's settings." },

    { ExplorerArea::DriveTestNode, L"Drive Test",
      L"When a disk can't be read, Casso Drive Test finds whether the problem is the disk or the drive. Choose Drive Test to open it "
      L"or take the tour." },
};



static const Step  s_kFullSendSteps[] =
{
    { ExplorerArea::None, L"Full Send",
      L"Full Send copies a stack of floppies from the computer to your PC. Put disks in any of the computer's drives, up to eight, "
      L"and keep feeding in new ones as it finishes each one. This window lists each disk as it arrives." },

    { ExplorerArea::None, L"Checked on arrival",
      L"Casso Explorer boots each image to check the copy and captures its thumbnail. If a disk doesn't boot, you'll see it "
      L"here and on the computer's screen, so you can send it again. Each image's file name comes from its catalog or the title "
      L"on its boot screen." },

    { ExplorerArea::None, L"Duplicates and copy protection",
      L"A disk you already sent is skipped unless you choose to send it again. Many copy-protected disks are detected and "
      L"saved as WOZ images. For one that isn't, right-click its drive, choose Create image, and save it as a WOZ." },

    { ExplorerArea::None, L"Where the images go",
      L"The images are saved in the Full Send folder under CassoLink. To change the folder or the image type, see "
      L"See more > Options > Full Send." },
};



static const Step  s_kStorageCardSteps[] =
{
    { ExplorerArea::None, L"Storage cards",
      L"A CFFA or A2Pico storage card in this PC's card reader opens here like a disk. Open it to see its volumes and the disk images on them." },

    { ExplorerArea::None, L"Initializing a card",
      L"Right-click the card and choose Initialize card for Apple to set it up for its adapter. Initializing erases the card." },

    { ExplorerArea::None, L"Drives on the card",
      L"Copy files and disk images onto the card, then assign the images the adapter exposes as drives." },
};



//  The tour is in the drive test window. This step is for a window that can't
//  open it.
static const Step  s_kDriveTestSteps[] =
{
    { ExplorerArea::DriveTestNode, L"Drive Test",
      L"Casso Drive Test checks an Apple II's 5.25-inch drives and disks. Choose Drive Test, then Take the tour." },
};



static const ExplorerWalkthroughTopics::Topic  s_kTopics[] =
{
    { ExplorerTopic::General,      "general",       L"&Casso Explorer",     s_kGeneralSteps     },
    { ExplorerTopic::DiskImage,    "disk-image",    L"Inside a &disk image", s_kDiskImageSteps  },
    { ExplorerTopic::Preview,      "preview",       L"The &preview pane",   s_kPreviewSteps     },
    { ExplorerTopic::Search,       "search",        L"&Search",             s_kSearchSteps      },
    { ExplorerTopic::CassoLink,    "cassolink",     L"Casso&Link",          s_kCassoLinkSteps   },
    { ExplorerTopic::FullSend,     "full-send",     L"&Full Send",          s_kFullSendSteps    },
    { ExplorerTopic::StorageCards, "storage-cards", L"S&torage cards",      s_kStorageCardSteps },
    { ExplorerTopic::DriveTest,    "drive-test",    L"D&rive Test",         s_kDriveTestSteps   },
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughTopics::GetTopics
//
////////////////////////////////////////////////////////////////////////////////

std::span<const ExplorerWalkthroughTopics::Topic> ExplorerWalkthroughTopics::GetTopics()
{
    return s_kTopics;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughTopics::GetTopic
//
////////////////////////////////////////////////////////////////////////////////

const ExplorerWalkthroughTopics::Topic & ExplorerWalkthroughTopics::GetTopic (ExplorerTopic id)
{
    const Topic *  found = &s_kTopics[0];



    for (const Topic & topic : s_kTopics)
    {
        if (topic.id == id)
        {
            found = &topic;
        }
    }

    return *found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughTopics::BuildSteps
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiWalkthroughStep> ExplorerWalkthroughTopics::BuildSteps (ExplorerTopic id)
{
    std::vector<DxuiWalkthroughStep>  steps;



    for (const Step & step : GetTopic (id).steps)
    {
        steps.push_back ({ (step.area == ExplorerArea::None) ? DxuiWalkthroughStep::kNoArea : static_cast<int> (step.area), step.title, step.body });
    }

    return steps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughTopics::BuildIntro
//
//  The welcome card ahead of the general walkthrough when it opens by
//  itself: take the tour now, later, or not at all, and where to find it.
//
////////////////////////////////////////////////////////////////////////////////

DxuiWalkthroughStep ExplorerWalkthroughTopics::BuildIntro()
{
    DxuiWalkthroughStep  intro;



    intro.title      = L"Welcome to Casso Explorer";
    intro.body       = L"Casso Explorer helps you manage your Apple II disk images. Click into them like a regular folder and copy or drag "
                       L"files in and out, just like normal files on your PC.\n\n"
                       L"CassoLink connects to your Apple II, browses the disks in its drives, and lets you copy individual files or whole "
                       L"disk images back and forth to your PC. On the computer, use Full Send to capture disk images in bulk, one after "
                       L"another, from all the drives on the computer.\n\n"
                       L"Would you like a quick tour of the window? To take it later, click See more at the end of the command bar and "
                       L"choose Walkthroughs.";
    intro.isIntro    = true;
    intro.closeLabel = L"No thanks";
    intro.nextLabel  = L"Take the tour";

    return intro;
}
