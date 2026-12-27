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

    DataBlockEntry  Add    (const std::string & name, const DebugAddress & first, Word last, DataBlockKind kind, int perLine);
    void            Insert (const DataBlockEntry & entry);

    //  An address with no bank removes the blocks of the memory mapped there
    //  now, and one in a bank the blocks of that bank.
    void   Remove    (const DebugAddress & first, Word last);
    void   Clear     ();
    bool   TryFindAt (Word address, DataBlockEntry & entry) const;

    const std::vector<DataBlockEntry> &  GetAll () const { return m_entries; }

    static std::string  MakeName (DataBlockKind kind, Word first);

private:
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

    bool   IsShownAt   (const DataBlockEntry & entry, Word address) const;
    void   RemoveWhere (Word first, Word last, const std::function<bool (const DataBlockEntry & entry)> & isInScope);

    std::vector<DataBlockEntry>  m_entries;
    View                         m_view;
};
