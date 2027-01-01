#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskAnswer
//
//  The user's answer for a disk with no ID: the ID of the disk they picked, as
//  32 hex digits, or empty for a new disk. Closing the prompt sets isChosen
//  to false, which ends the run with nothing written.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskAnswer
{
    bool         isChosen = false;
    std::string  diskId;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IDiskCheckPrompt
//
//  The messages and the confirmation of a writing test's disk check, for
//  DiskCheckGate. ShowBlocked and ShowWriteProtected display a message and
//  return without waiting for it to close. ConfirmErase displays the
//  confirmation with Cancel as the default button and returns true only
//  when the user explicitly confirms; Cancel or closing it returns false.
//  AskWhichDisk is the choice of a new disk or one in the catalog. While
//  either waits, keepWaiting is called every few seconds, so the Apple waits
//  as long as the user takes.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskCheckPrompt
{
public:
    using KeepWaitingFn = std::function<void()>;

    virtual ~IDiskCheckPrompt() = default;

    virtual void        ShowBlocked        (const std::string & message) = 0;
    virtual void        ShowWriteProtected (const std::string & message) = 0;
    virtual bool        ConfirmErase       (const std::string & text, const KeepWaitingFn & keepWaiting) = 0;
    virtual DiskAnswer  AskWhichDisk       (const KeepWaitingFn & keepWaiting) = 0;
};
