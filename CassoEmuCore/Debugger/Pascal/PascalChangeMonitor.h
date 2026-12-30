#pragma once

#include "Pch.h"

class  BreakpointTable;
struct Breakpoint;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalChangeSample
//
//  The value of a change breakpoint's expression, and the frame it was read in.
//  The words are those of a structure, whose text doesn't have all of it.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalChangeSample
{
    Word               mp = 0;
    std::string        text;
    std::vector<Word>  words;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalChangeMonitor
//
//  The breakpoints on a change of a Pascal expression. Each value is read at the
//  start of a line and compared with the one before it in the same frame, so the
//  machine stops after the line that changed it. A procedure that calls itself has
//  a value in each of its frames, and that of a frame is gone when it returns.
//
////////////////////////////////////////////////////////////////////////////////

class PascalChangeMonitor
{
public:
    struct Change
    {
        std::string  previous;
        std::string  value;
    };

    //  False for an expression that has no value now, with the frame it would be
    //  in, or 0 when nothing can be read here.
    using Read = std::function<bool (const Breakpoint & entry, PascalChangeSample & outSample)>;

    //  mp is that of the running procedure.
    void            Poll    (const BreakpointTable & table, Word mp, bool isAtStart, const Read & read);

    //  The change the breakpoint stops for now, or null.
    const Change *  FindHit (int id) const;

    //  The values are read again at the next poll, and the change is lost.
    void            Clear   () { m_states.clear(); }

    static bool     IsArmed (const BreakpointTable & table);

private:
    struct State
    {
        std::map<Word, PascalChangeSample>  values;       // by MP
        std::optional<Change>               hit;
    };

    std::map<int, State>  m_states;
};
