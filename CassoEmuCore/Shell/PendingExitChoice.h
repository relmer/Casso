#pragma once

#include "Pch.h"

#include "Debugger/ExitRequest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PendingExitChoice
//
//  The choices of a debugger EXIT, for the close that EXIT starts.
//  The CPU thread sets it and the UI thread takes it when the close begins,
//  so a close the user cancels clears it.
//
////////////////////////////////////////////////////////////////////////////////

class PendingExitChoice
{
public:
    void         Set  (const ExitRequest & request);
    ExitRequest  Take ();

private:
    std::mutex   m_mutex;
    ExitRequest  m_request;
};
