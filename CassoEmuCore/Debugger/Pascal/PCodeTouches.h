#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalPosition.h"

struct PascalView;
struct PCodeLine;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeTouches
//
//  What the p-code instruction at a stop reads and writes: the words of the
//  evaluation stack it takes, and the variable or the memory it loads, stores, or
//  has the address of.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeTouches
{
public:
    struct Item
    {
        enum class Kind
        {
            Stack,       // `number` is from 0, the word pushed last
            Local,       // `number` is the word's in the frame, as a listing counts them
            Global,      // the same, of the program
            Memory,
        };

        Kind  kind    = Kind::Memory;
        int   number  = 0;
        Word  address = 0;
        bool  isByte  = false;
        bool  isWrite = false;

        //  An address that can be of something other than a variable, as a string
        //  in the code is, so memory that isn't a variable's isn't listed.
        bool  isVariableOnly = false;

        bool  operator== (const Item & other) const = default;
    };

    struct Result
    {
        std::vector<Item>   items;       // the variables and memory, then the stack
        std::optional<int>  depth;       // the words on the stack after the instruction, when that is known
        int                 pushed = 0;
        std::vector<int>    next;        // the offsets it goes to, without a call's or a return's

        //  Whether a stop is where the instruction goes.
        bool  IsBefore (int offset, int stackWords) const;
    };

    using ReadWord = std::function<bool (Word address, Word & outValue)>;

    //  Absent for a procedure with no p-code in memory. Only the running
    //  procedure's instruction has stack words, and only between two instructions.
    static std::optional<Result>  Find (const PascalView & view, size_t frame, const ReadWord & readWord);

    //  The index of the instruction at an offset, the count of the lines for none.
    static size_t  FindLine    (const std::vector<PCodeLine> & lines, int offset);

private:
    static constexpr int  kWordBytes = 2;

    static void    AddVariable (const PascalView & view, size_t frame, const PCodeLine & line, const ReadWord & readWord, Result & ioResult);
    static void    AddIndirect (const PascalView & view, const PCodeLine & line, Result & ioResult);
    static void    RunStack    (const PascalView & view, const PascalPosition & position, const PCodeLine & line, Result & ioResult);
};
