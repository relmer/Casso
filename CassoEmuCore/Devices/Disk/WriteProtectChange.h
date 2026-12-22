#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WriteProtectChange
//
//  What the Disk menu's write-protect command changes on a mounted image, and
//  the words the user is shown about it.
//
//  TWO MECHANISMS, ONE COMMAND. A WOZ and a 2IMG file each have a
//  write-protect flag; no other format does, so the host file's read-only
//  attribute is used instead. An image can have both set at once, and
//  write-enabling it clears both, since either one protects the disk.
//
//  The decision and the text live here rather than in the shell so every
//  branch is reachable by a test. The shell carries out the plan it is handed
//  and shows the strings it is given.
//
////////////////////////////////////////////////////////////////////////////////

struct WriteProtectChange
{
    bool     protecting        = false;
    bool     changesImageFlag  = false;
    bool     changesAttribute  = false;
    wstring  fileName;

    WriteProtectFlagKind  flagKind = WriteProtectFlagKind::None;

    //  Protecting when neither mechanism is set, write-enabling otherwise.
    static WriteProtectChange  MakePlan         (WriteProtectFlagKind flagKind, bool imageFlag, bool readOnlyAttribute, const wstring & fileName);

    //  "WOZ" or "2IMG", for a sentence about the flag.
    static const wchar_t *     GetFlagOwner     (WriteProtectFlagKind flagKind);

    //  Whether the command would write-enable rather than write-protect.
    static bool                IsImageProtected (const WriteProtectInfo & wp);

    //  "Write-protect "x.dsk"" or "Write-enable "x.dsk"", with a long file
    //  name shortened in the middle so the row fits the dropdown.
    static wstring             GetMenuLabel     (bool isProtected, const wstring & fileName);

    //  The notice text for a change that was carried out.
    static wstring             DescribeResult   (const WriteProtectChange & change);
};
