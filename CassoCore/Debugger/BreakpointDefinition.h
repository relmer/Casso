#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinition
//
//  A breakpoint as the debugger window's controls define it: its type, and
//  the text the user typed into each field that type has. A disk
//  breakpoint's event is an index into DiskBreakSpecText::GetEventWords and
//  its drive is 0 for either, and its slot is 0 when none is given. `isOff` turns off a type that is a switch:
//  BRK, an interrupt, a BASIC error, an unwritten read, an unstable opcode,
//  a video line or a beam position.
//
//  A Pascal breakpoint has in its address what follows BP PASCAL, CHANGE or
//  ERROR: a procedure or a line, a variable, or an error number.
//
//  AppleWinBreakpointParser::TryMakeBreakpoint evaluates the fields into the
//  DebugCommand the session runs, with no command text in between.
//
////////////////////////////////////////////////////////////////////////////////

struct BreakpointDefinition
{
    enum class Type { Execute, Read, Write, ReadWrite, Value, Condition, Opcode, Brk, Interrupt, Disk, BasicLine, BasicVariable, BasicError,
                      PascalPlace, PascalChange, PascalError,
                      UnwrittenRead, UnstableOpcode, VideoLine, Beam, SourceLine };

    Type         type     = Type::Execute;
    bool         isBefore = false;
    bool         isOff    = false;
    std::string  address;
    std::string  value;
    std::string  condition;
    int          event    = 0;
    int          drive    = 0;
    std::string  arguments;
    std::string  file;
    int          slot     = 0;

    static BreakpointDefinition  MakeExecute (const std::string & address);
    static BreakpointDefinition  MakeSwitch  (Type type, bool isOn);
};
