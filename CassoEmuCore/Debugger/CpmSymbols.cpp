#include "Pch.h"

#include "Debugger/CpmSymbols.h"
#include "Debugger/SymbolTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  s_kPageZero / s_kpszBiosEntries
//
//  CP/M 2.2's, from Digital Research's System Alteration Guide. WBOOTE is the
//  guide's label for the warm start entry of the jump table, which differs from
//  the jump to it at WBOOT.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr std::pair<const char *, Word>  s_kPageZero[] =
{
    { "WBOOT", 0x0000 }, { "IOBYTE", 0x0003 }, { "CDISK", 0x0004 }, { "BDOS", CpmSymbols::kBdos },
    { "FCB",   0x005C }, { "FCB2",   0x006C }, { "DBUFF", 0x0080 }, { "TPA",  CpmSymbols::kTpa  },
};

static constexpr const char * s_kpszBiosEntries[] =
{
    "BOOT",   "WBOOTE", "CONST",  "CONIN",  "CONOUT", "LIST",  "PUNCH",  "READER",  "HOME",
    "SELDSK", "SETTRK", "SETSEC", "SETDMA", "READ",   "WRITE", "LISTST", "SECTRAN",
};





////////////////////////////////////////////////////////////////////////////////
//
//  CpmSymbols::FindBios
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> CpmSymbols::FindBios (const PeekFn & peek)
{
    Byte  warmStart = 0;
    Byte  low       = 0;
    Byte  high      = 0;
    Byte  bdos      = 0;
    Word  bios      = 0;



    if (!peek (0, warmStart) || !peek (1, low) || !peek (2, high) || !peek (kBdos, bdos) || warmStart != kJump || bdos != kJump)
    {
        return std::nullopt;
    }

    bios = (Word) ((low | (high << 8)) - kJumpBytes);

    if ((bios & kPageMask) != 0)
    {
        return std::nullopt;
    }

    return bios;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmSymbols::HasBios
//
////////////////////////////////////////////////////////////////////////////////

bool CpmSymbols::HasBios (const SymbolTable & symbols)
{
    SymbolInfo  entry;



    return symbols.TryFindSymbolIn (SymbolTableId::Main, s_kpszBiosEntries[0], entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpmSymbols::Fill
//
////////////////////////////////////////////////////////////////////////////////

void CpmSymbols::Fill (SymbolTable & symbols, std::optional<Word> bios)
{
    symbols.Clear (SymbolTableId::Main);

    for (const auto & [name, address] : s_kPageZero)
    {
        symbols.Add (SymbolTableId::Main, name, address);
    }

    for (size_t entry = 0; bios.has_value() && entry < std::size (s_kpszBiosEntries); entry++)
    {
        symbols.Add (SymbolTableId::Main, s_kpszBiosEntries[entry], (Word) (*bios + entry * kJumpBytes));
    }
}
