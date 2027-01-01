#pragma once

#include "Debugger/DebugAddress.h"
#include "Debugger/Reply.h"
#include "Debugger/SymbolFileReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable
//
//  Nine tables of name-to-address pairs, each enabled on its own. A name is
//  looked up without regard to case, across the enabled tables in AppleWin's
//  order: Main, Basic, Asm, User, User2, Src, Src2, Dos33, ProDos. An
//  address looks up the same way and gives the first name that holds it.
//
//  A constant, an assembler's equate, resolves by name like any symbol, but
//  its value is not an address: an address never looks up to it, so it
//  labels nothing in a disassembly, and a load offset leaves it where it is.
//
//  cc65 adds an underscore to a C name to make its label. In a table with C
//  names, draw is the C name of the label _draw. A C name resolves ahead of
//  every table's symbols, and only in its exact case, so draw is the
//  program's function and DRAW is the ROM's.
//
//  A symbol in a bank is found by its address only while the view resolver
//  returns that bank for the address. With no resolver it is found in every
//  bank.
//
////////////////////////////////////////////////////////////////////////////////

class SymbolTable
{
public:
    static constexpr int   kTableCount    = 9;
    static constexpr Word  kFirstFirmware = 0xC100;   // below it a built-in name is a memory location or a soft switch

    //  The memory the CPU accesses at an address now.
    using ViewResolver = std::function<DebugAddress (Word address)>;

    //  Which table a name or an address is looked up in first. The Z80's are
    //  in the order that ends with Main, since a program often has a label for
    //  CONOUT or START, which are built-in symbols too.
    enum class Order { MainFirst, MainLast };

    explicit SymbolTable (Order order = Order::MainFirst);

    //  The i-th table in that order.
    SymbolTableId  GetTableAt (int i) const { return (SymbolTableId) ((m_order == Order::MainFirst) ? i : (i + 1) % kTableCount); }

    void     SetViewResolver (ViewResolver resolver) { m_view.resolver = std::move (resolver); }

    void     Add          (SymbolTableId table, const std::string & name, const DebugAddress & address, bool isConstant = false, Word size = 0);
    bool     TryRemove    (SymbolTableId table, const std::string & name);
    void     Clear        (SymbolTableId table);
    void     SetEnabled   (SymbolTableId table, bool enabled);
    bool     IsEnabled    (SymbolTableId table) const;

    //  An address doesn't look up to a name in a hidden table, as while the
    //  program its file was made for isn't in memory; a name in it resolves.
    //  Clearing the table unhides it.
    void     SetHidden    (SymbolTableId table, bool isHidden);
    bool     IsHidden     (SymbolTableId table) const { return m_isHidden[(int) table]; }

    //  Whether a table's labels are from a cc65 C program. Clearing the
    //  table turns this off.
    void     SetCNames    (SymbolTableId table, bool hasCNames);
    bool     HasCNames    (SymbolTableId table) const { return m_hasCNames[(int) table]; }
    size_t   GetCount     (SymbolTableId table) const;
    void     GetAll       (SymbolTableId table, std::vector<SymbolInfo> & symbols) const;

    bool     TryResolve   (const std::string & name, Word & address, SymbolTableId & table) const;

    //  The space a symbol was defined in, the current view for one defined
    //  without a bank; false for a name no enabled table has.
    bool     TryGetSpace  (const std::string & name, DebugAddress & space) const;
    bool     TryFindName  (Word address, std::string & name, SymbolTableId & table) const;

    //  The same for an access to resolved, the memory the address was mapped
    //  to when a program accessed it, whatever is mapped there now. A
    //  resolved address in the current view looks up as TryFindName does.
    bool     TryFindAccessName (Word address, const DebugAddress & resolved, std::string & name, SymbolTableId & table) const;

    //  The symbol at the address, or the nearest one up to maxBack bytes
    //  before it, as "NEWSTT+3"; false with none in that span.
    bool     TryFindNearestName (Word address, Word maxBack, std::string & name) const;

    //  The same for code that ran at resolved, the address in its bank.
    bool     TryFindNearestAccessName (Word address, const DebugAddress & resolved, Word maxBack, std::string & name) const;

    //  The lookups with a C name in place of its label, for a list of
    //  routines.
    bool     TryFindRoutineName              (Word address, std::string & name) const;
    bool     TryFindNearestRoutineName       (Word address, Word maxBack, std::string & name) const;
    bool     TryFindRoutineAccessName        (Word address, const DebugAddress & resolved, std::string & name) const;
    bool     TryFindNearestRoutineAccessName (Word address, const DebugAddress & resolved, Word maxBack, std::string & name) const;

    //  Every enabled table's name for one address, in lookup order. One
    //  address carries two names wherever reading it and writing it operate
    //  different soft switches ($C000 is KBD read, 80STOREOFF written).
    void     FindNames    (Word address, std::vector<std::string> & names) const;

    // In one table only, whether or not it is enabled.
    bool  TryResolveIn  (SymbolTableId table, const std::string & name, Word & address) const;
    bool  TryFindNameIn (SymbolTableId table, Word address, std::string & name) const;

    // The symbol as stored, with its own spelling of the name.
    bool     TryFindSymbol   (const std::string & name, SymbolInfo & symbol) const;
    bool     TryFindSymbolIn (SymbolTableId table, const std::string & name, SymbolInfo & symbol) const;

    // How many bytes a symbol spans, where its file said: cc65's debug
    // files give a size for a label on data. False when none was given.
    bool     TryGetSize      (const std::string & name, Word & size) const;

    // A number that changes with every change to the tables, their enabled
    // state or their origins, and is never given to two tables' states.
    uint64_t  GetRevision    () const { return m_revision; }

    // A file in any format the reader knows, each address moved by offset.
    // A label in the banked region is placed in bank.
    HRESULT  LoadFrom     (SymbolTableId table, const std::string & content, int offset, size_t & loaded, std::string & error, const DebugAddress & bank = {});

    // Adds a file's symbols to what the table has, each label in the space.
    HRESULT  AddFrom      (SymbolTableId table, const std::string & content, const DebugAddress & space, std::string & error);

    // The files a table was loaded from, by file name, in load order; a
    // table filled any other way, such as a built-in one, has none.
    void                              AddOrigin  (SymbolTableId table, const std::string & fileName);
    const std::vector<std::string>  & GetOrigins (SymbolTableId table) const { return m_origins[(int) table]; }

    // The table in the Casso debug file format.
    std::string  Format   (SymbolTableId table) const;

    static bool         TryGetTableId (const std::string & commandName, SymbolTableId & table);
    static std::string  ToUpper       (const std::string & text);

private:
    struct Entry
    {
        std::string  name;
        std::string  upper;
        Word         address    = 0;
        bool         isConstant = false;
        Word         size       = 0;
        DebugAddress space;
    };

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

    bool             IsAt              (const Entry & entry, Word address) const;
    static uint64_t  TakeRevision      ();
    const Entry    * FindCEntry        (const std::string & name, SymbolTableId & table) const;
    bool             TryFindNear       (Word address, Word maxBack, bool isRoutine, std::string & name) const;
    int              GetNearestEntry   (int highest, int lowest) const;
    bool             TryFindNearAccess (Word address, const DebugAddress & resolved, Word maxBack, bool isRoutine, std::string & name) const;
    std::string      GetRoutineName    (const std::string & label, SymbolTableId table) const;
    void             NoteChange        () { m_revision = TakeRevision(); }

    std::vector<Entry>        m_tables[kTableCount];
    std::vector<std::string>  m_origins[kTableCount];
    Order                     m_order                  = Order::MainFirst;
    bool                      m_enabled[kTableCount]   = {};
    bool                      m_isHidden[kTableCount]  = {};
    bool                      m_hasCNames[kTableCount] = {};
    uint64_t                  m_revision               = TakeRevision();
    View                      m_view;
};
