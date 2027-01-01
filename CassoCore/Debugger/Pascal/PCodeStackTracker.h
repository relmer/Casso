#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PCodeDialect.h"

class  PCodeCalleeTable;
struct PCodeLine;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker
//
//  The size of the evaluation stack through a procedure, instruction by
//  instruction in address order. The stack is empty between two
//  statements, so a statement ends where the stack is empty.
//
//  A set is on the stack as its words and their count, and the count is known
//  only when the code pushes it as a constant or an operation makes the set. A
//  case selector is left on the stack by the jump to its XJP; the stack is taken
//  as empty after any jump.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeStackTracker
{
public:
    PCodeStackTracker (const PCodeCalleeTable & callees, int segment) : m_callees (callees), m_segment (segment) {}

    void  Run     (const PCodeLine & line);
    void  Clear   ()       { m_items.clear(); }
    bool  IsEmpty () const { return m_items.empty(); }

    //  The words on the stack. A set the count isn't known of has 0.
    int   GetWords  () const;
    void  PushWords (int words) { Push (words); }

    //  A word with a known value, as of a stopped machine. An instruction that
    //  takes a set or a long integer takes the words its count is for.
    void  PushValue (Word value) { Push (1, value); }

    //  The words the last instruction popped, and those it pushed, absent for a
    //  set or a long integer it made.
    int                 GetPopped () const { return m_popped; }
    std::optional<int>  GetPushed () const { return m_pushed; }

    //  False once an instruction took more than the stack had, or a call to a
    //  procedure that isn't in the table was run.
    bool  IsExact () const { return m_isExact; }

private:
    //  constant is the value, when an instruction pushed one. A set's words
    //  include its count.
    struct Item
    {
        int                 words = 1;
        std::optional<int>  constant;
        bool                isSet = false;
    };

    void  Push            (int words = 1, std::optional<int> constant = std::nullopt);
    void  PushSet         ();
    void  Pop             (int words = 1);
    void  PopSet          ();
    void  RunCall         (const PCodeLine & line, PCodeOp op);
    void  RunCompare      (const PCodeLine & line);
    void  RunStandard     (int procedure);
    void  RunLongInteger  ();

    const PCodeCalleeTable  & m_callees;
    int                       m_segment = 0;
    std::vector<Item>         m_items;
    bool                      m_isExact = true;
    int                       m_popped  = 0;
    std::optional<int>        m_pushed  = 0;
};
