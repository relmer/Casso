#pragma once

#include "Pch.h"

#include "SavedStateChoice.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PendingExitChoice
//
//  The saved-state choice of a debugger EXIT, for the close that EXIT starts.
//  The CPU thread sets it and the UI thread takes it when the close begins,
//  so a close the user cancels clears it.
//
////////////////////////////////////////////////////////////////////////////////

class PendingExitChoice
{
public:
    void                             Set  (std::optional<SavedStateChoice> choice);
    std::optional<SavedStateChoice>  Take ();

private:
    std::mutex                       m_mutex;
    std::optional<SavedStateChoice>  m_choice;
};
