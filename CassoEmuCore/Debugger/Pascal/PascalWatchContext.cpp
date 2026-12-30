#include "Pch.h"

#include "Debugger/Pascal/PascalWatchContext.h"

#include "Debugger/Pascal/IPascalMemory.h"
#include "Debugger/Pascal/PascalFrameWalker.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::GetWords
//
////////////////////////////////////////////////////////////////////////////////

void PascalWatchContext::GetWords (const PascalMachine & machine, const PascalFrame & frame, std::vector<PascalFrameWord> & outWords)
{
    constexpr int  kWordBytes = 2;
    int            parameters = frame.location.parameters / kWordBytes;
    int            total      = parameters + frame.location.data / kWordBytes;



    outWords.clear();

    for (int number = 1; number <= total; number++)
    {
        PascalFrameWord  word;



        word.number      = number;
        word.isParameter = number <= parameters;
        word.address     = (Word) (frame.mp + PascalMachine::kFirstWord + number * kWordBytes);

        if (!machine.GetMemory().TryPeekDataWord (word.address, word.value))
        {
            return;
        }

        outWords.push_back (word);
    }
}
