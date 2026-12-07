#include "Pch.h"

#include "CassoExplorer/Model/ExplorerHelpTopics.h"





static constexpr const char  s_kSearchHelp[] =
    "# Search\n"
    "\n"
    "Type in the search box to search the folder in the address bar and every folder below it, including inside "
    "the disk images and archives in them. The results list each file with the folder or disk it is on.\n"
    "\n"
    "## Words and patterns\n"
    "\n"
    "- A word matches file names or text within files. `hello` finds a file named HELLO and a BASIC program "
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
    "- Write `AND`, `OR` and `NOT` in capitals.\n"
    "\n"
    "## Properties\n"
    "\n"
    "A property and a colon before a value match that property only.\n"
    "\n"
    "- `name:` the file name: `name:hello`, `name:*.bas`.\n"
    "- `ext:` the extension, with or without its period: `ext:woz`.\n"
    "- `content:` text within the file: `content:\"game over\"`.\n"
    "- `folder:` the folder the file is in, and `path:` its full path: `folder:games`.\n"
    "- `type:` the extension or a part of the file type: `type:applesoft`.\n"
    "- `kind:` the Windows kind of file: `kind:folder`, `kind:picture`.\n"
    "- `size:` a size in bytes, KB, MB or GB: `size:>100KB`. Or a word: `empty`, `tiny` (up to 16 KB), `small` "
    "(up to 1 MB), `medium` (up to 128 MB), `large` (up to 1 GB), `huge` (up to 4 GB) or `gigantic`.\n"
    "- `datemodified:`, `datecreated:` and `dateaccessed:` a date, written the way Windows writes dates on this PC: "
    "`datemodified:>12/1/2026`. Or `today`, `yesterday`, `this week`, `last week`, `this month`, `last month`, "
    "`this year` or `last year`: `datemodified:this week`.\n"
    "- `attributes:` `hidden`, `system`, `readonly`, `compressed`, `archive` or `encrypted`.\n"
    "- Any other Windows property by its name, such as `author:`, matches its text.\n"
    "\n"
    "## Comparing\n"
    "\n"
    "After a property's colon:\n"
    "\n"
    "- `=` is equal to, and `<>` is not equal to.\n"
    "- `<`, `>`, `<=` and `>=` compare numbers, sizes and dates: `size:<=140KB`.\n"
    "- `~<` starts with, `~=` contains, and `~!` doesn't contain: `name:~<ultima`.\n"
    "- Two dots between two values are a range: `size:100KB..1MB`.\n"
    "\n"
    "## Windows' search index\n"
    "\n"
    "In a folder that the Windows search index covers, Windows runs the search, in its Advanced Query Syntax: the "
    "syntax of File Explorer's search box. Inside disk images and archives, and in folders the index doesn't cover, "
    "Casso Explorer runs the search, in the syntax on this page, which follows Advanced Query Syntax.\n";



static constexpr const char  s_kCassoLinkHelp[] =
    "# CassoLink\n"
    "\n"
    "CassoLink moves files and whole disks between **Casso Explorer** and an **Apple II**: a real one, or one "
    "running in Casso.\n"
    "\n"
    "## Connecting an Apple\n"
    "\n"
    "1. **Add the connection.** Choose **Add a CassoLink connection** in the CassoLink folder, and pick how the "
    "Apple is connected:\n"
    "   - **Serial**: a null-modem cable from an Apple //c's port 2, or from a Super Serial Card, to a COM port "
    "or a USB serial adapter.\n"
    "   - **Wi-Fi modem**: a serial Wi-Fi modem on the Apple's port 2.\n"
    "   - **Uthernet II**: the card in a ][+ or //e on this PC's network.\n"
    "   - **Cassette ports**: two audio cables to a ][+ or //e, from this PC's sound output to the Apple's "
    "cassette input, and from the Apple's cassette output to this PC's sound input. A 140K disk takes about 15 "
    "minutes each way.\n"
    "   - **Emulated**: an Apple running in Casso, with its serial port on TCP. A running Casso is listed under "
    "CassoLink without being added.\n"
    "2. **Start CassoLink on the Apple.** With no CassoLink disk yet, Casso Explorer puts a small loader into the "
    "Apple:\n"
    "   - On a serial cable: at the Apple's prompt, type `IN#2` (on a Super Serial Card, `IN#` and its slot), then "
    "press Return; type `Ctrl+A 14B`, then press Return; then choose **Bootstrap the Apple** on the connection's "
    "menu. The rest is typed in over the cable.\n"
    "   - On the cassette ports: choose **Bootstrap the Apple** on the connection's menu, and follow its steps.\n"
    "3. **Click the connection** under CassoLink. Its drives are listed once the connection is made.\n"
    "4. **Make a CassoLink disk.** Put a floppy you can erase in one of the Apple's drives, and choose **Write "
    "CassoLink disk to** on that drive's menu. Next time, boot that disk instead of bootstrapping.\n"
    "\n"
    "An Uthernet II has no bootstrap. Boot the CassoLink disk on that Apple: it gets an address by DHCP, and is "
    "listed under CassoLink without being added.\n"
    "\n"
    "## The CassoLink boot disk\n"
    "\n"
    "Choose **Save CassoLink disk image** on the CassoLink folder's menu to save the disk as an image, for a "
    "floppy emulator, a storage card, a disk writer on this PC, or an emulator. The disk finds a //c's serial "
    "ports, a Super Serial Card in any slot and an Uthernet II, and connects on the first one this PC connects "
    "to. For a Wi-Fi modem, save the disk from the connection's menu instead, so it dials this PC.\n"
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
    "Press F on the Apple to archive a stack of floppies, then Space to begin. Each new disk is saved to the Full "
    "Send folder under CassoLink.\n"
    "\n"
    "To recognize a disk already sent without reading all of it, CassoLink compares a few tracks, which can match "
    "on different disks. When a disk matches, it isn't read, and on the Apple you can choose to send it anyway. Casso "
    "Explorer's status lists the image it matches. If you send it, its whole contents are compared, and an exact "
    "copy is discarded and counted as a duplicate.\n"
    "\n"
    "## ADTPro\n"
    "\n"
    "A CassoLink connection can also serve the ADTPro client on the Apple. See "
    "[ADTPro-compatible servers](help:adtpro).\n";



static constexpr const char  s_kAdtProHelp[] =
    "# ADTPro-compatible servers\n"
    "\n"
    "[ADTPro](https://adtpro.com) is a program for an Apple II that sends and receives whole disks as image "
    "files, over a serial cable or a network. An ADTPro-compatible server connection serves the standard ADTPro "
    "client on the Apple as ADTPro's server does, from the folder listed under it.\n"
    "\n"
    "## Using it\n"
    "\n"
    "1. Start ADTPro on the Apple, set to the connection's speed.\n"
    "2. Use ADTPro's menu on the Apple as with ADTPro's server:\n"
    "   - **Send** puts a disk from the Apple into the folder as an image.\n"
    "   - **Receive** writes an image from the folder onto a disk in the Apple.\n"
    "   - **Dir** lists the folder, and **CD** moves into a folder inside it.\n"
    "   - **VSDrive** serves Virtual.po and Virtual2.po from the folder as drives the Apple can open.\n"
    "\n"
    "## Notes\n"
    "\n"
    "- Files dropped onto the folder in Casso Explorer land there, ready for **Receive**.\n"
    "- The connection is open while Casso Explorer runs, so the PC is there when the Apple starts ADTPro.\n"
    "- A request for a file or folder outside the folder fails, so the Apple cannot read or write anything else "
    "on this PC.\n"
    "- With **Receive**, an Apple running ADTPro can write the CassoLink boot disk to a floppy: save the disk "
    "into the folder first.\n"
    "- A CassoLink connection can do more: browse catalogs, copy single files, and read or write whole disks "
    "from Casso Explorer. See [CassoLink](help:cassolink).\n";



static const ExplorerHelpTopics::Topic  s_kTopics[] =
{
    { ExplorerHelpTopic::Search,    "search",    L"Search",                     s_kSearchHelp    },
    { ExplorerHelpTopic::CassoLink, "cassolink", L"CassoLink",                  s_kCassoLinkHelp },
    { ExplorerHelpTopic::AdtPro,    "adtpro",    L"ADTPro-compatible servers",  s_kAdtProHelp    },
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
//  The topic of a "help:" link; false for any other link.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerHelpTopics::TryParseLink (std::string_view url, ExplorerHelpTopic & outId)
{
    bool  found = false;



    if (url.starts_with (kLinkScheme))
    {
        for (const Topic & topic : s_kTopics)
        {
            if (url.substr (kLinkScheme.size()) == topic.key)
            {
                outId = topic.id;
                found = true;
            }
        }
    }

    return found;
}
