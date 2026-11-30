#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendBootResults.h"
#include "CassoLink/FullSend/FullSendFolder.h"
#include "CassoLink/FullSend/FullSendLink.h"
#include "CassoLink/FullSend/FullSendQuips.h"
#include "CassoLink/FullSend/FullSendScreen.h"

class FullSendStatus;





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendContext
//
//  What the steps of one Full Send share: the Apple, the folder, the Full
//  Send window's status, the Apple's screen and the boot checks' results.
//
////////////////////////////////////////////////////////////////////////////////

class FullSendContext
{
public:
    FullSendContext (IFullSendLink & link, FullSendStatus & status, FullSendFolder & folder);

    HRESULT  ShowScreen      ();
    void     Report          (const std::string & text, int drive = 0);
    HRESULT  WriteManifest   ();
    HRESULT  FindMovedImages (const FullSendFolder::RowMatch & matches);

    //  A 3.5-inch drive of the round by its number; nullptr for drive 1 or 2,
    //  or a drive not listed.
    const FullSendDrive  * FindBlockDrive (int drive) const;

    //  A 3.5-inch drive's blocks, for a disk of another size put in it.
    void                   SetBlockCount  (int drive, uint32_t blocks);

    IFullSendLink               & link;
    FullSendStatus              & status;
    FullSendFolder              & folder;
    FullSendScreen                screen;
    FullSendQuips                 quips;
    FullSendBootResults           boots;
    std::vector<FullSendDrive>    blockDrives;
};
