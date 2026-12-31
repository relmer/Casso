#include "Pch.h"

#include "Debugger/SymbolTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  s_kSymbolTableNames
//
//  The table each SYM<name> command and bare table name selects.
//
////////////////////////////////////////////////////////////////////////////////

struct SymbolTableName
{
    const char     * name;
    SymbolTableId    id;
};

static constexpr SymbolTableName s_kSymbolTableNames[] =
{
    { "MAIN",   SymbolTableId::Main   }, { "BASIC",  SymbolTableId::Basic  }, { "ASM",   SymbolTableId::Asm   },
    { "USER",   SymbolTableId::User   }, { "USER2",  SymbolTableId::User2  }, { "SRC",   SymbolTableId::Src   },
    { "SRC2",   SymbolTableId::Src2   }, { "DOS33",  SymbolTableId::Dos33  }, { "DOS",   SymbolTableId::Dos33 },
    { "PRODOS", SymbolTableId::ProDos }, { "PRO",    SymbolTableId::ProDos },
};





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::SymbolTable
//
//  Main, Basic and User start enabled, as AppleWin loads them at startup.
//
////////////////////////////////////////////////////////////////////////////////

SymbolTable::SymbolTable (Order order) :
    m_order (order)
{
    m_enabled[(int) SymbolTableId::Main]  = true;
    m_enabled[(int) SymbolTableId::Basic] = true;
    m_enabled[(int) SymbolTableId::User]  = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::Add
//
//  A name already in the table takes the new address, kind and size.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolTable::Add (SymbolTableId table, const std::string & name, Word address, bool isConstant, Word size)
{
    std::vector<Entry> & entries = m_tables[(int) table];
    std::string          upper   = ToUpper (name);



    NoteChange();

    for (Entry & entry : entries)
    {
        if (entry.upper == upper)
        {
            entry.address    = address;
            entry.isConstant = isConstant;
            entry.size       = size;
            return;
        }
    }

    entries.push_back ({ name, upper, address, isConstant, size });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TakeRevision
//
//  One counter for every table, so two tables' states never share a number.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t SymbolTable::TakeRevision()
{
    static std::atomic<uint64_t>  next = 0;



    return ++next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryGetSize
//
//  Across the enabled tables in their order, as a name resolves.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryGetSize (const std::string & name, Word & size) const
{
    std::string    upper  = ToUpper (name);
    SymbolTableId  table  = SymbolTableId::Main;
    const Entry  * cEntry = FindCEntry (name, table);



    if (cEntry != nullptr)
    {
        size = cEntry->size;
        return size > 0;
    }

    for (int i = 0; i < kTableCount; ++i)
    {
        if (!m_enabled[i])
        {
            continue;
        }

        for (const Entry & entry : m_tables[i])
        {
            if (entry.upper == upper)
            {
                size = entry.size;
                return entry.size > 0;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryRemove
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryRemove (SymbolTableId table, const std::string & name)
{
    std::string  upper   = ToUpper (name);
    size_t       removed = std::erase_if (m_tables[(int) table], [&upper] (const Entry & entry) { return entry.upper == upper; });



    NoteChange();

    return removed > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::Clear
//
////////////////////////////////////////////////////////////////////////////////

void SymbolTable::Clear (SymbolTableId table)
{
    m_tables[(int) table].clear();
    m_origins[(int) table].clear();
    m_isHidden[(int) table]  = false;
    m_hasCNames[(int) table] = false;

    NoteChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::AddOrigin
//
//  A file loaded again into the same table is listed once.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolTable::AddOrigin (SymbolTableId table, const std::string & fileName)
{
    std::vector<std::string>  & origins = m_origins[(int) table];



    if (std::ranges::find (origins, fileName) == origins.end())
    {
        origins.push_back (fileName);
        NoteChange();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::SetEnabled
//
////////////////////////////////////////////////////////////////////////////////

void SymbolTable::SetEnabled (SymbolTableId table, bool enabled)
{
    m_enabled[(int) table] = enabled;

    NoteChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::SetHidden
//
////////////////////////////////////////////////////////////////////////////////

void SymbolTable::SetHidden (SymbolTableId table, bool isHidden)
{
    if (m_isHidden[(int) table] != isHidden)
    {
        m_isHidden[(int) table] = isHidden;
        NoteChange();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::SetCNames
//
////////////////////////////////////////////////////////////////////////////////

void SymbolTable::SetCNames (SymbolTableId table, bool hasCNames)
{
    if (m_hasCNames[(int) table] != hasCNames)
    {
        m_hasCNames[(int) table] = hasCNames;
        NoteChange();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::FindCEntry
//
//  The label of a C name, in the enabled tables of C programs that are in
//  memory. Null for a name that isn't one.
//
////////////////////////////////////////////////////////////////////////////////

const SymbolTable::Entry * SymbolTable::FindCEntry (const std::string & name, SymbolTableId & table) const
{
    bool  isIdentifier = !name.empty() && (isalpha ((unsigned char) name[0]) || name[0] == '_');



    for (int i = 0; isIdentifier && i < kTableCount; i++)
    {
        if (!m_enabled[i] || m_isHidden[i] || !m_hasCNames[i])
        {
            continue;
        }

        for (const Entry & entry : m_tables[i])
        {
            if (!entry.isConstant && entry.name.size() == name.size() + 1 && entry.name[0] == '_' && entry.name.ends_with (name))
            {
                table = (SymbolTableId) i;
                return &entry;
            }
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::IsEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::IsEnabled (SymbolTableId table) const
{
    return m_enabled[(int) table];
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::GetCount
//
////////////////////////////////////////////////////////////////////////////////

size_t SymbolTable::GetCount (SymbolTableId table) const
{
    return m_tables[(int) table].size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::GetAll
//
//  In address order.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolTable::GetAll (SymbolTableId table, std::vector<SymbolInfo> & symbols) const
{
    for (const Entry & entry : m_tables[(int) table])
    {
        symbols.push_back ({ entry.name, entry.address, table, entry.isConstant, entry.size });
    }

    std::stable_sort (symbols.begin(), symbols.end(), [] (const SymbolInfo & a, const SymbolInfo & b) { return a.address < b.address; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryResolve
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryResolve (const std::string & name, Word & address, SymbolTableId & table) const
{
    const Entry  * cEntry = FindCEntry (name, table);



    if (cEntry != nullptr)
    {
        address = cEntry->address;
        return true;
    }

    for (int i = 0; i < kTableCount; ++i)
    {
        SymbolTableId  each = GetTableAt (i);

        if (m_enabled[(int) each] && TryResolveIn (each, name, address))
        {
            table = each;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryFindNearestName
//
//  The name at the address, or the nearest one below it and the distance in
//  hex. A built-in name below the firmware is a memory location or a soft
//  switch and not a routine, so code past one is not labeled from it:
//  $0820 is not MSLOT+$28.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryFindNearestName (Word address, Word maxBack, std::string & name) const
{
    return TryFindNear (address, maxBack, false, name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryFindNearestRoutineName
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryFindNearestRoutineName (Word address, Word maxBack, std::string & name) const
{
    return TryFindNear (address, maxBack, true, name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryFindRoutineName
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryFindRoutineName (Word address, std::string & name) const
{
    return TryFindNear (address, 0, true, name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryFindNear
//
//  The name at the address or up to maxBack bytes before it: a routine's is
//  its C name where it has one.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryFindNear (Word address, Word maxBack, bool isRoutine, std::string & name) const
{
    SymbolTableId  table = SymbolTableId::Main;
    std::string    found;



    for (int back = 0; back <= (int) maxBack && back <= (int) address; back++)
    {
        bool  isFound = TryFindName ((Word) (address - back), found, table);
        bool  isData  = back > 0 && (table == SymbolTableId::Main || table == SymbolTableId::Basic) && address - back < kFirstFirmware;



        if (isFound && !isData)
        {
            if (isRoutine && m_hasCNames[(int) table] && found.size() > 1 && found[0] == '_')
            {
                found.erase (0, 1);
            }

            name = (back == 0) ? found : std::format ("{}+${:X}", found, back);
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryFindName
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryFindName (Word address, std::string & name, SymbolTableId & table) const
{
    for (int i = 0; i < kTableCount; ++i)
    {
        SymbolTableId  each = GetTableAt (i);

        if (m_enabled[(int) each] && !m_isHidden[(int) each] && TryFindNameIn (each, address, name))
        {
            table = each;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::FindNames
//
//  Every name an address carries, rather than the first one found.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolTable::FindNames (Word address, std::vector<std::string> & names) const
{
    for (int i = 0; i < kTableCount; i++)
    {
        int  each = (int) GetTableAt (i);

        if (!m_enabled[each] || m_isHidden[each])
        {
            continue;
        }

        for (const Entry & entry : m_tables[each])
        {
            if (entry.address == address && !entry.isConstant)
            {
                names.push_back (entry.name);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryResolveIn
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryResolveIn (SymbolTableId table, const std::string & name, Word & address) const
{
    std::string  upper = ToUpper (name);



    for (const Entry & entry : m_tables[(int) table])
    {
        if (entry.upper == upper)
        {
            address = entry.address;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryFindSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryFindSymbol (const std::string & name, SymbolInfo & symbol) const
{
    SymbolTableId  table  = SymbolTableId::Main;
    const Entry  * cEntry = FindCEntry (name, table);



    if (cEntry != nullptr)
    {
        symbol = { name, cEntry->address, table, false, cEntry->size };
        return true;
    }

    for (int i = 0; i < kTableCount; ++i)
    {
        SymbolTableId  each = GetTableAt (i);

        if (m_enabled[(int) each] && TryFindSymbolIn (each, name, symbol))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryFindSymbolIn
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryFindSymbolIn (SymbolTableId table, const std::string & name, SymbolInfo & symbol) const
{
    std::string  upper = ToUpper (name);



    for (const Entry & entry : m_tables[(int) table])
    {
        if (entry.upper == upper)
        {
            symbol = { entry.name, entry.address, table, entry.isConstant };
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryFindNameIn
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryFindNameIn (SymbolTableId table, Word address, std::string & name) const
{
    for (const Entry & entry : m_tables[(int) table])
    {
        if (entry.address == address && !entry.isConstant)
        {
            name = entry.name;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::LoadFrom
//
//  The table is replaced by the file's symbols. The offset moves every label
//  and no constant.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SymbolTable::LoadFrom (SymbolTableId table, const std::string & content, int offset, size_t & loaded, std::string & error)
{
    HRESULT                       hr     = S_OK;
    std::vector<SymbolFileEntry>  symbols;
    SymbolFileFormat              format = SymbolFileFormat::Unknown;



    loaded = 0;

    hr = SymbolFileReader::Read (content, symbols, format, error);
    CHR (hr);

    Clear (table);

    for (const SymbolFileEntry & symbol : symbols)
    {
        Add (table, symbol.name, symbol.isConstant ? symbol.address : (Word) (symbol.address + offset), symbol.isConstant, symbol.size);
    }

    loaded = symbols.size();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::Format
//
//  NAME=$ADDR lines in address order, which the reader takes back. The
//  constants follow the labels under their own heading, so they load back
//  as constants.
//
////////////////////////////////////////////////////////////////////////////////

std::string SymbolTable::Format (SymbolTableId table) const
{
    std::vector<SymbolInfo>  symbols;
    std::string              text      = "; by address\n";
    std::string              constants;



    GetAll (table, symbols);

    for (const SymbolInfo & symbol : symbols)
    {
        std::string & section = symbol.isConstant ? constants : text;



        section += std::format ("{}=${:04X}\n", symbol.name, symbol.address);
    }

    if (!constants.empty())
    {
        text += std::format ("; {}\n", SymbolFileReader::kConstantsHeading) + constants;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::TryGetTableId
//
//  SYMMAIN, SYMBASIC, SYMASM, SYMUSER, SYMUSER2, SYMSRC, SYMSRC2, SYMDOS33,
//  SYMDOS, SYMPRODOS and SYMPRO, or a bare table name such as MAIN.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolTable::TryGetTableId (const std::string & commandName, SymbolTableId & table)
{
    std::string  upper = ToUpper (commandName);



    if (upper.starts_with ("SYM"))
    {
        upper = upper.substr (3);
    }

    for (const SymbolTableName & candidate : s_kSymbolTableNames)
    {
        if (upper == candidate.name)
        {
            table = candidate.id;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolTable::ToUpper
//
////////////////////////////////////////////////////////////////////////////////

std::string SymbolTable::ToUpper (const std::string & text)
{
    std::string  upper (text);



    for (char & ch : upper)
    {
        ch = (char) toupper ((unsigned char) ch);
    }

    return upper;
}
