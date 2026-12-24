#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SameDiskAnswer
//
//  The user's answer for a disk whose ID can't be read. Closing the prompt is
//  Canceled, which ends the run with nothing written.
//
////////////////////////////////////////////////////////////////////////////////

enum class SameDiskAnswer
{
    Canceled,
    Same,
    Different,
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
//  AskSameDisk is the choice of "Same disk" or "Different disk". While either
//  waits, keepWaiting is called every few seconds, so the Apple waits as long
//  as the user takes.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskCheckPrompt
{
public:
    using KeepWaitingFn = std::function<void()>;

    virtual ~IDiskCheckPrompt() = default;

    virtual void            ShowBlocked        (const std::string & message) = 0;
    virtual void            ShowWriteProtected (const std::string & message) = 0;
    virtual bool            ConfirmErase       (const std::string & text, const KeepWaitingFn & keepWaiting) = 0;
    virtual SameDiskAnswer  AskSameDisk        (const std::string & text, const KeepWaitingFn & keepWaiting) = 0;
};
