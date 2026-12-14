#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IDiskCheckPrompt
//
//  The messages and the confirmation of a writing test's disk check, for
//  DiskCheckGate. ShowBlocked and ShowWriteProtected display a message and
//  return without waiting for it to close. ConfirmErase displays the
//  confirmation with Cancel as the default button and returns true only
//  when the user explicitly confirms; Cancel, closing it, or no answer in
//  time returns false.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskCheckPrompt
{
public:
    virtual ~IDiskCheckPrompt() = default;

    virtual void  ShowBlocked        (const std::string & message) = 0;
    virtual void  ShowWriteProtected (const std::string & message) = 0;
    virtual bool  ConfirmErase       (const std::string & text)    = 0;
};
