#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockEditBuffer
//
//  The pending edits on a volume's blocks and the undo stack over them, the
//  same as the sector editor's: typing overwrites in place, so a block
//  always has 512 bytes, and a typed character takes the high bit of the
//  byte it replaces. Each typed digit or character, each whole block set and
//  each discard is one action for Undo and Redo. A block's bytes when its
//  first edit began are saved, so a byte is changed where the two differ.
//  Pure.
//
////////////////////////////////////////////////////////////////////////////////

class BlockEditBuffer
{
public:
    static constexpr size_t  kBlockBytes = 512;

    using Block = std::array<Byte, kBlockBytes>;

    //  `base` is the block as it is in the image, used for its first edit.
    bool  TypeHexDigit  (uint32_t block, const Block & base, int offset, bool isHighNibble, wchar_t digit);
    bool  TypeCharacter (uint32_t block, const Block & base, int offset, wchar_t ch);
    bool  SetBlock      (uint32_t block, const Block & base, const Block & bytes);

    //  Overwrites from `offset` with pasted hex or text, stopping at the end
    //  of the block, as one action. Returns the bytes written; `outOverflow`
    //  has the bytes that didn't fit. Hex text that doesn't read as pairs of
    //  hex digits writes nothing.
    int   Paste (uint32_t block, const Block & base, int offset, const std::wstring & text, bool isTextColumn, int & outOverflow);

    bool  Undo    ();
    bool  Redo    ();
    bool  CanUndo () const { return m_undoAt > 0; }
    bool  CanRedo () const { return m_undoAt < m_actions.size(); }

    //  The block and the first byte the next undo or redo changes; false
    //  when there's none.
    bool  GetUndoAt (uint32_t & outBlock, int & outOffset) const;
    bool  GetRedoAt (uint32_t & outBlock, int & outOffset) const;

    //  Each action has a number from a counter that every buffer shares, so
    //  two images' edits make one undo order: the newest action to undo,
    //  and the oldest to redo, has the next turn. 0 for no action to undo
    //  or redo.
    uint64_t  GetUndoSequence () const { return CanUndo() ? m_actions[m_undoAt - 1].sequence : 0; }
    uint64_t  GetRedoSequence () const { return CanRedo() ? m_actions[m_undoAt].sequence : 0; }

    //  The next number of the shared counter, for a save to have a place in
    //  the same undo order as the edits.
    static uint64_t  TakeSequence () { return ++s_lastSequence; }

    void  DiscardAll   ();
    void  DiscardBlock (uint32_t block);

    //  A block's bytes with its pending edits.
    void  Overlay    (uint32_t block, Block & ioBytes) const;
    bool  IsChanged  (uint32_t block, int offset) const;
    bool  HasChanges (uint32_t block) const;

    //  The blocks with changed bytes, ascending, and how many bytes changed.
    vector<uint32_t>  GetChangedBlocks  () const;
    int               CountChangedBytes () const;
    bool              IsEmpty           () const { return CountChangedBytes() == 0; }
    bool              HasSameChanges    (const BlockEditBuffer & other) const;

private:
    struct Pending
    {
        Block  atStart = {};
        Block  bytes   = {};
    };

    struct Action
    {
        std::map<uint32_t, Pending>  before;
        std::map<uint32_t, Pending>  after;
        uint64_t                     sequence = 0;
    };

    static uint64_t  s_lastSequence;

    Pending &  Begin  (uint32_t block, const Block & base);
    bool       Change (uint32_t block, const Block & base, int offset, Byte value);
    void       Record (const std::map<uint32_t, Pending> & before);

    static bool  FindChange (const Action & action, uint32_t & outBlock, int & outOffset);

    std::map<uint32_t, Pending>  m_pending;
    vector<Action>               m_actions;
    size_t                       m_undoAt      = 0;
    size_t                       m_digitAction = SIZE_MAX;
    uint32_t                     m_digitBlock  = 0;
    int                          m_digitOffset = -1;
};
