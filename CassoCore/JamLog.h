#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  JamLog
//
//  The machine's positions at which a jammed CPU counted a cycle and ran no
//  instruction. A step is added while the CPU is jammed, which is rare, so
//  the log costs an instruction nothing. A replay through a jam adds the same
//  positions again.
//
////////////////////////////////////////////////////////////////////////////////

class JamLog
{
public:
    //  Positions [from, to).
    struct Span
    {
        uint64_t  from = 0;
        uint64_t  to   = 0;

        bool  operator== (const Span &) const = default;
    };

    explicit JamLog (const uint64_t * position) : m_position (position) {}

    //  A jammed step at the machine's position.
    void      AddStep         ();

    //  The jammed steps from position on are discarded.
    void      DropFrom        (uint64_t position);

    //  The jammed steps in [from, to).
    uint64_t  CountIn         (uint64_t from, uint64_t to) const;

    //  Adds the parts of span with instructions to outSpans, oldest first.
    void      AddInstructions (const Span & span, std::vector<Span> & outSpans) const;

private:
    const uint64_t     * m_position = nullptr;
    std::vector<Span>    m_jams;                // oldest first, none touching another
};
