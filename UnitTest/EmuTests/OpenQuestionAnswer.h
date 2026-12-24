#pragma once

#include "Pch.h"
#include "Devices/Disk/DiskImageStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  OpenQuestionAnswer
//
//  An answer to the question a drive has open, sent with its id, as from the
//  shell. With no question open the id is zero, and nothing is done.
//
////////////////////////////////////////////////////////////////////////////////

struct OpenQuestionAnswer
{
    static void Give (DiskImageStore & store, int slot, int drive, ChangeAction action, const std::string & savePath = std::string())
    {
        store.GetChangeActions().ResolvePendingChange (slot, drive, store.GetSharedState (slot, drive)->GetQuestion().id, action, savePath);
    }
};
