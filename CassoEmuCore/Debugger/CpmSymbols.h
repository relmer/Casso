#pragma once

class SymbolTable;





////////////////////////////////////////////////////////////////////////////////
//
//  CpmSymbols
//
//  The built-in symbols of the Z80's main table: CP/M's locations in page zero
//  and, while CP/M is in memory, the entries of the BIOS jump table.
//
////////////////////////////////////////////////////////////////////////////////

class CpmSymbols
{
public:
    using PeekFn = std::function<bool (Word, Byte &)>;

    static constexpr Word  kBdos = 0x0005;
    static constexpr Word  kTpa  = 0x0100;

    //  The address of the BIOS jump table, from the jump at 0000 to its second
    //  entry. Empty while page zero doesn't have CP/M's two jumps. The table
    //  isn't read, because the Apple's ROM is mapped over it while the 6502
    //  waits for a key.
    static std::optional<Word>  FindBios (const PeekFn & peek);

    //  Whether the table has the BIOS entries.
    static bool                 HasBios  (const SymbolTable & symbols);

    //  Replaces the main table's symbols.
    static void                 Fill     (SymbolTable & symbols, std::optional<Word> bios);

private:
    static constexpr Byte  kJump      = 0xC3;
    static constexpr Word  kJumpBytes = 3;
    static constexpr Word  kPageMask  = 0x00FF;
};
