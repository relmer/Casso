#include "Pch.h"

#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "CassoExplorer/Model/DriveTestHelp.h"





static constexpr const char  s_kSearchHelp[] =
    "# Search\n"
    "\n"
    "Type in the search box to search the folder in the address bar and every folder below it, including the disk "
    "images and archives in them. Each result includes the folder or disk the file is on.\n"
    "\n"
    "## Words and patterns\n"
    "\n"
    "- A word matches file names or text within files. `hello` matches a file called HELLO and a BASIC program "
    "that prints HELLO.\n"
    "- Put a phrase in quotes: `\"game over\"`.\n"
    "- A pattern with `*` or `?` matches file names only: `*.dsk`, `*dos*`, `TEST?.BAS`.\n"
    "- A regular expression between slashes matches file names only: `/^ultima [0-9]/`.\n"
    "- Capitals and small letters match each other.\n"
    "\n"
    "## Combining words\n"
    "\n"
    "- Words separated by spaces must all match: `basic game`. `AND` between them is the same.\n"
    "- `OR` matches either word: `ultima OR wizardry`.\n"
    "- `NOT`, or a `-` before a word, excludes the files that match it: `game NOT demo`, `game -demo`.\n"
    "- Parentheses group words: `(ultima OR wizardry) -save`.\n"
    "- Write `AND`, `OR`, and `NOT` in capitals.\n"
    "\n"
    "## Properties\n"
    "\n"
    "Type a property and a colon before a value to match only that property.\n"
    "\n"
    "- `name:` the file name: `name:hello`, `name:*.bas`.\n"
    "- `ext:` the extension, with or without its period: `ext:woz`.\n"
    "- `content:` text within the file: `content:\"game over\"`.\n"
    "- `folder:` the folder the file is in, and `path:` its full path: `folder:games`.\n"
    "- `type:` the extension or a part of the file type: `type:applesoft`.\n"
    "- `kind:` the Windows kind of file: `kind:folder`, `kind:picture`.\n"
    "- `size:` a size in bytes, KB, MB, or GB: `size:>100KB`. Or a word: `empty`, `tiny` (up to 16 KB), `small` "
    "(up to 1 MB), `medium` (up to 128 MB), `large` (up to 1 GB), `huge` (up to 4 GB), or `gigantic`.\n"
    "- `datemodified:`, `datecreated:`, and `dateaccessed:` a date, written the way Windows writes dates on this "
    "PC: `datemodified:>12/1/2026`. Or `today`, `yesterday`, `this week`, `last week`, `this month`, `last month`, "
    "`this year`, or `last year`: `datemodified:this week`.\n"
    "- `attributes:` `hidden`, `system`, `readonly`, `compressed`, `archive`, or `encrypted`.\n"
    "- Any other Windows property by its name, such as `author:`, matches its text.\n"
    "\n"
    "## Comparing\n"
    "\n"
    "After a property's colon:\n"
    "\n"
    "- `=` is equal to, and `<>` is not equal to.\n"
    "- `<`, `>`, `<=`, and `>=` compare numbers, sizes, and dates: `size:<=140KB`.\n"
    "- `~<` starts with, `~=` contains, and `~!` doesn't contain: `name:~<ultima`.\n"
    "- Two dots between two values are a range: `size:100KB..1MB`.\n"
    "\n"
    "This syntax follows Windows' Advanced Query Syntax, the syntax of File Explorer's search box, and works in "
    "every folder, disk image, and archive.\n";



static constexpr const char  s_kCassoLinkHelp[] =
    "# CassoLink\n"
    "\n"
    "CassoLink moves files and whole disks between **Casso Explorer** and an **Apple II**: a real one, or one "
    "running in Casso.\n"
    "\n"
    "## Connecting an Apple computer\n"
    "\n"
    "The first time, choose **Get started** in the CassoLink folder, or **Get started with CassoLink** on its "
    "menu. Check off what you have, and follow the steps to make a CassoLink disk and save the connection. To "
    "add a connection yourself:\n"
    "\n"
    "1. **Add the connection.** Choose **Add a CassoLink connection** in the CassoLink folder, and pick how the "
    "computer is connected:\n"
    "   - **Serial**: a null-modem cable from a Super Serial Card, or from an Apple //c's serial port, to a COM "
    "port or a USB serial adapter.\n"
    "   - **Wi-Fi modem**: a serial Wi-Fi modem on a Super Serial Card or a //c's serial port.\n"
    "   - **Uthernet II**: the card in a ][+ or //e on this PC's network.\n"
    "   - **Cassette ports**: two audio cables to a ][+ or //e, from this PC's sound output to the computer's "
    "cassette input, and from the computer's cassette output to this PC's sound input.\n"
    "   - **Emulated**: an Apple computer running in Casso, with its serial port on TCP. A running Casso is listed under "
    "CassoLink without being added.\n"
    "2. **Start CassoLink on the computer.** If you don't have a CassoLink disk yet, choose **Bootstrap the computer** "
    "on the connection's menu and follow its steps.\n"
    "3. **Click the connection** under CassoLink. Its drives are listed once the connection is made.\n"
    "4. **Make a CassoLink disk.** Put a floppy you can erase in one of the computer's drives, and choose **Write "
    "CassoLink disk to** on that drive's menu. Next time, boot that disk instead of bootstrapping.\n"
    "\n"
    "An Uthernet II can't be bootstrapped, so get the CassoLink disk to that computer another way: save the disk "
    "image for a floppy emulator, a storage card, or a disk writer, or receive it with ADTPro (see "
    "[ADTPro-compatible servers](help:adtpro)). Boot the disk on the computer. The computer is assigned an address by "
    "DHCP and is listed under CassoLink without being added.\n"
    "\n"
    "## The CassoLink boot disk\n"
    "\n"
    "Choose **Save CassoLink disk image** on the CassoLink folder's menu to save the disk as an image, for a "
    "floppy emulator, a storage card, a disk writer on this PC, or an emulator. The disk boots on an Apple computer with a "
    "//c serial port, a Super Serial Card in any slot, or an Uthernet II. For a Wi-Fi modem, save the disk from "
    "the connection's menu instead. That disk has this PC's address to dial.\n"
    "\n"
    "## Once connected\n"
    "\n"
    "- Open a drive to browse its catalog, and select a file to preview it.\n"
    "- Drag files to and from a drive to copy them.\n"
    "- Drag a drive to a folder to make an image of the whole disk, or drag an image onto a drive to write it to "
    "the disk.\n"
    "- After changing the disk in a drive, open the drive again, or press F5, to read the new disk.\n"
    "\n"
    "## Full Send\n"
    "\n"
    "Press F on the computer to archive a stack of floppies, then Space to begin. Each new disk is saved to the Full "
    "Send folder under CassoLink. A disk already sent is skipped, and on the computer you can choose to send it "
    "anyway.\n"
    "\n"
    "## ADTPro\n"
    "\n"
    "A CassoLink connection can also serve the ADTPro client on the computer. See "
    "[ADTPro-compatible servers](help:adtpro).\n";



static constexpr const char  s_kAdtProHelp[] =
    "# ADTPro-compatible servers\n"
    "\n"
    "[ADTPro](https://adtpro.com) is a program for an Apple II that sends and receives whole disks as image "
    "files, over a serial cable, a network, or audio cables. An ADTPro-compatible server connection serves the "
    "standard ADTPro client on the computer, from the folder listed under it.\n"
    "\n"
    "## Using it\n"
    "\n"
    "1. Start ADTPro on the computer, set to the connection's speed.\n"
    "2. Use ADTPro's menu on the computer:\n"
    "   - **Send** puts a disk from the computer into the folder as an image.\n"
    "   - **Receive** writes an image from the folder onto a disk in the computer.\n"
    "   - **Dir** lists the folder, and **CD** moves into a folder inside it.\n"
    "   - **VSDrive** serves Virtual.po and Virtual2.po from the folder as drives the computer can open.\n"
    "\n"
    "## Notes\n"
    "\n"
    "- Files dropped onto the folder in Casso Explorer are ready for **Receive**.\n"
    "- The connection is open while Casso Explorer runs, so ADTPro can be started on the computer at any time.\n"
    "- A request for a file or folder outside the folder fails, so the computer can't read or write anything else "
    "on this PC.\n"
    "- With **Receive**, an Apple computer running ADTPro can write the CassoLink boot disk to a floppy. Save the disk "
    "into the folder first.\n"
    "- A CassoLink connection can do more: browse catalogs, copy single files, and read or write whole disks "
    "from Casso Explorer. See [CassoLink](help:cassolink).\n";



static const ExplorerHelpTopics::Topic  s_kTopics[] =
{
    { ExplorerHelpTopic::Search,    "search",    L"Search",                     s_kSearchHelp    },
    { ExplorerHelpTopic::CassoLink, "cassolink", L"CassoLink",                  s_kCassoLinkHelp },
    { ExplorerHelpTopic::AdtPro,    "adtpro",    L"ADTPro-compatible servers",  s_kAdtProHelp    },
    { ExplorerHelpTopic::DriveTest, "drivetest", L"Casso Drive Test",           DriveTestHelp::GetMarkdown() },
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpTopics::GetTopics
//
////////////////////////////////////////////////////////////////////////////////

std::span<const ExplorerHelpTopics::Topic> ExplorerHelpTopics::GetTopics()
{
    return s_kTopics;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpTopics::GetTopic
//
////////////////////////////////////////////////////////////////////////////////

const ExplorerHelpTopics::Topic & ExplorerHelpTopics::GetTopic (ExplorerHelpTopic id)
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
//  ExplorerHelpTopics::TryParseLink
//
//  The topic of a "help:" link, and the key of its heading, which is empty for a
//  link to the page; false for any other link.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerHelpTopics::TryParseLink (std::string_view url, ExplorerHelpTopic & outId, std::string & outSection)
{
    size_t  hash  = url.find ('#');
    bool    found = false;



    if (url.starts_with (kLinkScheme))
    {
        for (const Topic & topic : s_kTopics)
        {
            if (url.substr (kLinkScheme.size(), (hash == std::string_view::npos) ? hash : hash - kLinkScheme.size()) == topic.key)
            {
                outId      = topic.id;
                outSection = (hash == std::string_view::npos) ? std::string() : std::string (url.substr (hash + 1));
                found      = true;
            }
        }
    }

    return found;
}
