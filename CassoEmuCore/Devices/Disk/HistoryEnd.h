#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryEnd
//
//  Why the history after the machine's position is gone while a disk can be
//  older than its file. NotReplayed is a replay that failed. Discarded is a
//  machine that goes on from a point in the past, after a yes to the question
//  or a debugger client's command.
//
////////////////////////////////////////////////////////////////////////////////

enum class HistoryEnd
{
    NotReplayed,
    Discarded,
};
