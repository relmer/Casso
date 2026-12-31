#pragma once

#include "Debugger/DebugAddress.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockEntry
//
//  A range the disassembler shows as data, with how many items go on a line.
//
////////////////////////////////////////////////////////////////////////////////

struct DataBlockEntry
{
    std::string    name;
    Word           first   = 0;
    Word           last    = 0;
    DataBlockKind  kind    = DataBlockKind::Bytes;
    int            perLine = 8;
    ProjectLevel   level   = ProjectLevel::Machine;
    DebugAddress   space;                 // the space first and last are in
};





////////////////////////////////////////////////////////////////////////////////
//
//  DataBlockTable
//
//  The data directives' ranges, kept in address order without overlap: a new
//  block takes its range from any it covers, and X removes, trims or splits
//  what it touches. A block added with no given name is called after its
//  kind and address, B_0300 or T_0800; an inserted block's name is used as
//  it is, even an empty one.
//
//  Each debug project level has a separate list. GetAll and TryFindAt combine
//  them, with an inner level's block over an outer one's, which is whole again
//  once the inner level ends. A new block takes its range from the inner
//  levels' blocks, and X removes it from every level.
//
//  Blocks in two banks can have the same addresses. A block in a bank is
//  found by an address only while the view resolver returns that bank for
//  it. With no resolver it is found in every bank.
//
////////////////////////////////////////////////////////////////////////////////

class DataBlockTable
{
public:
    //  The memory being read at an address now.
    using ViewResolver = std::function<DebugAddress (Word address)>;

    void   SetViewResolver (ViewResolver resolver) { m_view.resolver = std::move (resolver); }

    DataBlockEntry  Add    (const std::string & name, const DebugAddress & first, Word last, DataBlockKind kind, int perLine, ProjectLevel level = ProjectLevel::Machine);
    void            Insert (const DataBlockEntry & entry);

    //  An address with no bank removes the blocks of the memory mapped there
    //  now, and one in a bank the blocks of that bank.
    void   Remove      (const DebugAddress & first, Word last);
    void   Clear       ();
    void   ClearLevel  (ProjectLevel level);
    bool   TryFindAt   (Word address, DataBlockEntry & entry) const;

    //  Moves the block at an address to a level.
    bool   TrySetLevel (Word address, ProjectLevel level);

    const std::vector<DataBlockEntry> &  GetAll      () const                   { return m_entries; }
    const std::vector<DataBlockEntry> &  GetAllAt    (ProjectLevel level) const { return m_levels[(size_t) level]; }

    static std::string  MakeName (DataBlockKind kind, Word first);

private:
    using Entries = std::vector<DataBlockEntry>;

    //  A copy of a table has no resolver, and a table assigned from another
    //  uses the one it had, since a resolver reads the machine of the session
    //  that set it.
    struct View
    {
        ViewResolver  resolver;

        View            ()             = default;
        View            (const View &) {}
        View & operator= (const View &) { return *this; }
    };

    static void  RemoveFrom      (Entries & entries, Word first, Word last, const std::function<bool (const DataBlockEntry & entry)> & isInScope);
    static void  RemoveSameSpace (Entries & entries, const DataBlockEntry & block);
    bool         IsShownAt       (const DataBlockEntry & entry, Word address) const;
    void         Combine         ();

    Entries                                         m_entries;
    std::array<Entries, ProjectLevelNames::kCount>  m_levels;
    View                                            m_view;
};
