#include "Pch.h"

#include "Ui/Debugger/ConsoleUndo.h"

#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndo::TryParse
//
////////////////////////////////////////////////////////////////////////////////

bool ConsoleUndo::TryParse (const std::string & line, bool & redo, int & count)
{
    std::istringstream  stream (line);
    std::string         word;
    std::string         rest;
    int                 typed = 0;



    stream >> word;

    if (!word.empty() && (word[0] == '/' || word[0] == '!'))
    {
        word.erase (0, 1);
    }

    std::ranges::transform (word, word.begin(), [] (char c) { return (char) toupper ((unsigned char) c); });

    if (word != "UNDO" && word != "REDO")
    {
        return false;
    }

    redo  = (word == "REDO");
    count = 1;

    if (stream >> rest)
    {
        typed = atoi (rest.c_str());

        if (typed < 1 || rest.find_first_not_of ("0123456789") != std::string::npos)
        {
            return false;
        }

        count = typed;
    }

    return !(stream >> rest);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndo::Begin
//
////////////////////////////////////////////////////////////////////////////////

void ConsoleUndo::Begin (const IDebugTarget & target, bool isPaused)
{
    m_isBegun = isPaused;

    if (!isPaused)
    {
        return;
    }

    if (!m_image)
    {
        m_image = std::make_unique<DebugMemoryImage>();
    }

    target.TakeMemoryImage (*m_image);
    m_registers = target.GetRegisters();
    m_cycles    = target.GetCycleCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndo::End
//
////////////////////////////////////////////////////////////////////////////////

void ConsoleUndo::End (const IDebugTarget & target, bool isPaused, const std::string & line)
{
    std::unique_ptr<DebugMemoryImage>  after;
    Step                               step;



    //  A line that ran the machine, or ran while it was running, puts every
    //  step out of date, as does a run since the last step.
    if (!m_isBegun || !isPaused || target.GetCycleCount() != m_cycles || m_cycles != m_stepCycles)
    {
        Clear();
    }

    if (!m_isBegun || !isPaused || target.GetCycleCount() != m_cycles)
    {
        m_isBegun = false;
        return;
    }

    m_isBegun = false;

    after = std::make_unique<DebugMemoryImage>();
    target.TakeMemoryImage (*after);

    //  A line that switched a bank, as IN and OUT can, left other memory at
    //  the same addresses. The bytes differ without having been written, and
    //  an earlier step's bytes would be put back in the wrong bank.
    if (m_image->regions != after->regions)
    {
        Clear();
        return;
    }

    for (size_t address = 0; address < DebugMemoryImage::kBytes; address++)
    {
        //  I/O reads are not the memory a command wrote.
        if (after->regions[address / DebugMemoryImage::kPageBytes] == MemoryRegion::Io)
        {
            continue;
        }

        if (m_image->readable[address] && after->readable[address] && m_image->bytes[address] != after->bytes[address])
        {
            step.bytes.push_back ({ (Word) address, m_image->bytes[address], after->bytes[address] });
        }
    }

    step.line   = line;
    step.before = m_registers;
    step.after  = target.GetRegisters();

    if (step.bytes.empty() && IsSameRegisters (step.before, step.after))
    {
        return;
    }

    m_stepCycles = m_cycles;
    m_undo.push_back (std::move (step));
    m_redo.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndo::Undo
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> ConsoleUndo::Undo (IDebugTarget & target, bool isPaused, bool redo, int count)
{
    std::vector<Step>         & from  = redo ? m_redo : m_undo;
    std::vector<Step>         & to    = redo ? m_undo : m_redo;
    const char                * verb  = redo ? "Redid" : "Undid";
    std::vector<std::string>    lines;



    if (!isPaused)
    {
        return { "Pause the machine to undo or redo a command." };
    }

    if (target.GetCycleCount() != m_stepCycles)
    {
        Clear();
    }

    if (from.empty())
    {
        return { redo ? "Nothing to redo." : "Nothing to undo." };
    }

    for (int i = 0; i < count && !from.empty(); i++)
    {
        Apply (target, from.back(), redo);
        lines.push_back (std::format ("{}: {}", verb, from.back().line));
        to.push_back (std::move (from.back()));
        from.pop_back();
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndo::Clear
//
////////////////////////////////////////////////////////////////////////////////

void ConsoleUndo::Clear()
{
    m_undo.clear();
    m_redo.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndo::IsSameRegisters
//
////////////////////////////////////////////////////////////////////////////////

bool ConsoleUndo::IsSameRegisters (const Cpu6502Registers & a, const Cpu6502Registers & b)
{
    return a.pc == b.pc && a.a == b.a && a.x == b.x && a.y == b.y && a.sp == b.sp && a.p == b.p;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndo::Apply
//
//  A byte goes back through TryPatch, as a memory window's edit does, so a
//  command's change to ROM goes back too.
//
////////////////////////////////////////////////////////////////////////////////

void ConsoleUndo::Apply (IDebugTarget & target, const Step & step, bool redo)
{
    for (const ByteChange & change : step.bytes)
    {
        (void) target.TryPatch (change.address, redo ? change.after : change.before);
    }

    target.SetRegisters (redo ? step.after : step.before);
}
