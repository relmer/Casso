#pragma once

#include "Pch.h"

class  PascalMachine;
struct PascalFrame;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalFrameWord
//
//  A parameter or local word of a procedure, by its number in the frame.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalFrameWord
{
    int   number      = 0;
    bool  isParameter = false;     // a function's result is counted with its parameters
    Word  address     = 0;
    Word  value       = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext
//
//  The variables of an active procedure. Without a listing they are the
//  words of its frame: the parameters first, and then the locals.
//
////////////////////////////////////////////////////////////////////////////////

class PascalWatchContext
{
public:
    static void  GetWords (const PascalMachine & machine, const PascalFrame & frame, std::vector<PascalFrameWord> & outWords);
};
