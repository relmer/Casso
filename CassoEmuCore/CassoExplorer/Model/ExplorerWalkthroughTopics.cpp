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
      L"Disk and tape images in the folders Casso has used, most recently used first.\n\n"
      L"Under it are the stock disks Casso downloads, the demo disks that come with Casso, and Sample disks: a few disks to "
      L"open while you follow these walkthroughs." },

    { ExplorerArea::CassoLinkNode, L"The CassoLink node",
      L"An Apple II connected to this PC, real or emulated, is listed here with its drives. Connect a real Apple with a serial "
      L"cable, a Wi-Fi modem, an Uthernet II or the cassette ports. An Apple running in Casso is listed without being added. "
      L"Open a drive to see its disk and copy files and whole disks either way.\n\n"
      L"Choose Add a CassoLink connection to set one up. The CassoLink walkthrough, in Help > Walkthroughs, covers the rest." },

    { ExplorerArea::PreviewPane, L"The preview pane",
      L"The selected file as it appeared on the Apple: BASIC listed in color, pictures on a monitor, programs disassembled with "
      L"labels, and documents formatted.\n\n"
      L"Select a disk image for its thumbnail, which is its boot screen, the Apples it boots on, and the disk drawn as the Disk "
      L"Inspector or the Block Inspector draws it. Alt+P turns the pane on and off." },

    { ExplorerArea::StatusBar, L"The status bar",
      L"The number of items in the folder and how many are selected, and the free space on a disk image. While CassoLink copies a "
      L"disk, its progress is here too.\n\n"
      L"At the right, the zoom enlarges the preview." },

    { ExplorerArea::None, L"Disk images open like folders",
      L"Double-click a disk image to open it. DOS 3.3, ProDOS, Pascal, CP/M, SOS and HFS disks open like folders, in WOZ, DSK, "
      L"PO, NIB, 2MG and HDV files. So do ShrinkIt, Binary II and ZIP archives, and the disks inside them.\n\n"
      L"To see one, open Sample disks under the Casso node, then Samples.zip." },

    { ExplorerArea::None, L"Search inside disks",
      L"Search a folder of disk images for a file name or for text, and the results list the files on the disks that match, "
      L"even on disks inside archives.\n\n"
      L"In Sample disks, search for content:cassowary." },

    { ExplorerArea::None, L"Drag files in and out",
      L"Copy, rename and delete files as in File Explorer. Drag a file from one disk to another, or out to Windows: BASIC arrives "
      L"as a listing, text as text and pictures as PNG files.\n\n"
      L"Drag a Windows file onto a disk and it goes the other way." },

    { ExplorerArea::None, L"Insert or boot in Casso",
      L"Right-click a disk image and choose Insert into Casso drive 1 or drive 2 to put it in a running Casso, or Open in Casso "
      L"to boot it in a new one." },

    { ExplorerArea::None, L"Find duplicates",
      L"Right-click a folder and choose Find duplicates for the disks and files that appear more than once in it and the folders "
      L"below it.\n\n"
      L"Disk list, on the same menu, lists every disk image in the folder with its file system and volume name." },

    { ExplorerArea::None, L"Full Send",
      L"Full Send copies a stack of floppies from a real Apple. Start it on the Apple, then put the disks in its drives one "
      L"after another. Each disk arrives in the Full Send folder under CassoLink, booted and checked, with its title for a file name." },

    { ExplorerArea::None, L"The CassoLink ProDOS virtual drive disk",
      L"Boot the CassoLink ProDOS virtual drive disk on the Apple, and two disk images on this PC appear on the Apple as ProDOS "
      L"drives, read and written over the CassoLink connection.\n\n"
      L"Choose the two images in the connection's settings." },

    { ExplorerArea::None, L"The Disk Inspector",
      L"Select a disk image and choose File > Inspect / repair. The Disk Inspector draws the disk track by track and sector by "
      L"sector, lists every problem on it and repairs the ones it can. A 3.5-inch or hard disk image opens in the Block Inspector.\n\n"
      L"Try it on Disk Inspector Sampler.woz in Sample disks. Help > Walkthroughs has these cards and the others." },
};



static const Step  s_kDiskImageSteps[] =
{
    { ExplorerArea::None, L"Inside a disk image",
      L"The list has the disk's files with their Apple types, sizes and load addresses. A folder on a ProDOS disk opens like any "
      L"folder.\n\n"
      L"Click Back, or a part of the address bar, to go back out of the disk." },

    { ExplorerArea::PreviewPane, L"Previewing a file",
      L"Select a file to see it as it appeared on the Apple. Right-click the preview for its options, such as the monitor a "
      L"picture appears on or the type the file is read as." },

    { ExplorerArea::None, L"Copying files out",
      L"Drag files to another disk, or to a folder in Windows, where they arrive converted: BASIC as a listing, text as text and "
      L"pictures as PNG files.\n\n"
      L"Choose Copy to folder with options, on the right-click menu, to pick the conversion." },

    { ExplorerArea::Search, L"Searching a disk",
      L"Type in the search box to search this disk and the folders on it." },
};



static const Step  s_kPreviewSteps[] =
{
    { ExplorerArea::PreviewPane, L"The preview pane",
      L"The selected file as it appeared on the Apple. A picture appears on a color, green, amber or white monitor with Casso's "
      L"CRT effects. Right-click it to change the monitor or turn the effects off." },

    { ExplorerArea::PreviewPane, L"A disk image's preview",
      L"Select a disk image for its thumbnail, which is its boot screen, the Apples it boots on, and the disk drawn as the Disk "
      L"Inspector or the Block Inspector draws it." },

    { ExplorerArea::StatusBar, L"Zoom",
      L"The zoom at the right of the status bar enlarges the preview. Alt+Shift+P expands the preview over the whole tab." },
};



static const Step  s_kSearchSteps[] =
{
    { ExplorerArea::Search, L"Searching",
      L"Search looks in this folder and every folder below it, inside disk images and archives too. The results list each file "
      L"with the disk it is on." },

    { ExplorerArea::Search, L"File names or text",
      L"Words match file names or text within files, such as a line of a BASIC program. A pattern such as *.dsk or "
      L"*dos* matches file names only. Put a phrase in quotes." },

    { ExplorerArea::Search, L"Windows search syntax",
      L"Search also takes Windows' Advanced Query Syntax, the syntax of File Explorer's search box: AND, OR and NOT, "
      L"name: or content: for names or text only, and properties such as size:>100KB and datemodified:this week.\n\n"
      L"Hover over the search box and choose Learn more about search for the full syntax." },
};



static const Step  s_kCassoLinkSteps[] =
{
    { ExplorerArea::CassoLinkNode, L"CassoLink",
      L"CassoLink connects an Apple II to this PC, a real one or one running in Casso. Its drives are listed here beside the "
      L"PC's, and files and whole disks "
      L"copy either way." },

    { ExplorerArea::None, L"Connecting the Apple",
      L"Connect a real Apple with a null-modem serial cable, a serial Wi-Fi modem, an Uthernet II on your network, or audio "
      L"cables to the cassette ports, which are slower. Choose "
      L"Add a CassoLink connection under CassoLink and pick how the Apple is connected.\n\n"
      L"An Apple running in Casso, and an Uthernet II booted from the CassoLink disk, are listed without being added." },

    { ExplorerArea::None, L"Starting CassoLink on the Apple",
      L"Boot the CassoLink disk on the Apple. With no disk, choose Bootstrap the Apple on the connection's menu. Over a "
      L"serial cable a small loader is typed into the Apple, and over the cassette ports the loader is sent as sound." },

    { ExplorerArea::CassoLinkNode, L"The Apple's drives",
      L"Open a drive to see the disk in it, and drag files to and from it. Right-click a drive and choose Create image to save "
      L"the whole disk as an image on this PC." },

    { ExplorerArea::None, L"Full Send",
      L"For a stack of disks, start Full Send on the Apple. Each disk arrives in the Full Send folder under CassoLink, booted "
      L"and checked." },

    { ExplorerArea::None, L"The CassoLink ProDOS virtual drive disk",
      L"Boot the CassoLink ProDOS virtual drive disk on the Apple, and two disk images on this PC appear on the Apple as ProDOS "
      L"drives, read and written over the CassoLink connection. Choose the two images in the connection's settings." },
};



static const Step  s_kFullSendSteps[] =
{
    { ExplorerArea::None, L"Full Send",
      L"Full Send copies every disk put in the Apple's drives, up to eight drives, with no prompt between disks. This window "
      L"lists each disk as it arrives." },

    { ExplorerArea::None, L"Checked on arrival",
      L"Each image is booted on this PC to confirm a good copy. A disk that didn't boot is reported here and on the Apple's "
      L"screen, so it can be sent again. Each image's file name comes from its catalog or the title on its boot screen." },

    { ExplorerArea::None, L"Duplicates and copy protection",
      L"A disk already sent is skipped unless you choose to send it again. Many copy-protected disks are detected and saved as "
      L"WOZ images. For one that isn't, choose Create image on its drive's menu and save it as a WOZ." },

    { ExplorerArea::None, L"Where the images go",
      L"The images are in the Full Send folder under CassoLink. The Full Send page of View > Options sets the folder and the "
      L"image type." },
};



static const Step  s_kStorageCardSteps[] =
{
    { ExplorerArea::None, L"Storage cards",
      L"A CFFA or A2Pico storage card in this PC's card reader opens here like a disk, with its volumes and the disk images on it." },

    { ExplorerArea::None, L"Initializing a card",
      L"Right-click the card and choose Initialize card for Apple to set it up for its adapter. Initializing erases the card." },

    { ExplorerArea::None, L"Drives on the card",
      L"Copy files and disk images onto the card, then assign the images the adapter exposes as drives." },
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
