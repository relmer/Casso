#pragma once

#include "Pch.h"
#include "Debugger/DebugProcessor.h"
#include "Debugger/ProjectLevel.h"

#include "Debugger/DebugAddress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WatchItem
//
////////////////////////////////////////////////////////////////////////////////

//  basicName is a BASIC watch's Applesoft variable, as Applesoft writes it;
//  empty for an address. A watch typed in the watch pane is resolved once
//  to its kind, with the text typed as its expression: a register's
//  name, a symbol's, whose address is looked up again at each read, or an
//  expression evaluated at each read. A `.b` or `.w` suffix on an address,
//  a symbol or an expression reads the byte or the word there. A C watch
//  is a variable path of the loaded llvm-mos program, read at each stop, and
//  a Pascal watch a variable of a loaded compiler listing or a part of one.
//  The address, and the registers and memory in an expression, are the
//  processor's; a BASIC, a C, or a Pascal watch is always the 6502's.
struct WatchItem
{
    enum class Kind
    {
        Address,
        Basic,
        Register,
        Symbol,
        Expression,
        C,
        Pascal,
    };

    int             id         = 0;
    Word            address    = 0;
    bool            enabled    = true;
    std::string     basicName;
    Kind            kind       = Kind::Address;
    std::string     expression;
    DebugAddress    space;                    // the space address is in; the current view for a machine without banks
    DebugProcessor  processor  = DebugProcessor::M6502;

    //  The debug project level it is saved in; ProjectItemLevels::Assign sets it.
    std::optional<ProjectLevel>  level;

    //  The width of a text's `.b`, `.w` or `.s` suffix, in either case: 1
    //  for a byte, 2 for a word, kTextWidth for text, 0 for none; base is the
    //  text before the suffix.
    static constexpr int  kTextWidth = -1;

    static int  SplitWidth (const std::string & text, std::string & base);

    //  The processor a typed text's `Z80:` or `M6502:` prefix specifies, in
    //  either case, or none; base is the text after the prefix.
    static std::optional<DebugProcessor>  SplitProcessor (const std::string & text, std::string & base);
};





////////////////////////////////////////////////////////////////////////////////
//
//  WatchTable
//
//  A numbered address list: AppleWin's display watches, zero-page pointers
//  and bookmarks each use one. Ids count up from 0 within the list and are
//  not reused after a clear, except that clearing the whole list starts
//  numbering over. AddAt fills a given slot, as ZP0-ZP7 do, replacing what
//  was there.
//
////////////////////////////////////////////////////////////////////////////////

class WatchTable
{
public:
    int   Add           (const DebugAddress & address, DebugProcessor processor = DebugProcessor::M6502);
    int   AddBasic      (const std::string & name);
    int   AddTyped      (WatchItem item);
    int   AddAt         (int id, const DebugAddress & address);
    bool  TryClear      (int id);
    void  ClearAll      ();
    bool  TrySetEnabled (int id, bool enabled);
    bool  TrySetLevel   (int id, ProjectLevel level);
    bool  TryFind       (int id, WatchItem & item) const;

    //  An entry's id changed, and the id the next Add takes, as a debug
    //  project restores them. TryChangeId fails if the id is taken.
    bool  TryChangeId   (int from, int to);
    int   GetNextId     () const     { return m_nextId; }
    void  SetNextId     (int nextId) { m_nextId = nextId; }

    const std::vector<WatchItem> &  GetAll () const { return m_items; }

private:
    std::vector<WatchItem>  m_items;
    int                     m_nextId = 0;
};
