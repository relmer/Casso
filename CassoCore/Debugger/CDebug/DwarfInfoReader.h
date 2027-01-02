#pragma once

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/DwarfAbbrev.h"
#include "Debugger/CDebug/DwarfLocation.h"

class DwarfSections;
class ElfImage;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfInfoReader
//
//  Builds a CDebugInfo from DWARF 5 .debug_info and the sections it refers
//  to. Every DIE is read first, so a reference can point forward or into
//  another unit, then the tree is turned into units, types, functions,
//  scopes, and variables.
//
//  A construct outside this set does not fail the load: a type
//  becomes CType::Kind::Unsupported, a location becomes NotAvailable, a unit
//  that cannot be decoded is dropped, and each adds a line to skippedItems.
//
////////////////////////////////////////////////////////////////////////////////

class DwarfInfoReader
{
public:
    static HRESULT  Read (const ElfImage & elf, CDebugInfo & out, std::string & error);
    static HRESULT  Read (const DwarfSections & sections, CDebugInfo & out, std::string & error);

private:
    static constexpr uint16_t  kVersion             = 5;
    static constexpr uint32_t  kDwarf64Escape       = 0xffffffff;
    static constexpr uint64_t  kDefaultStrBase      = 8;
    static constexpr uint64_t  kDefaultAddrBase     = 8;
    static constexpr uint64_t  kDefaultListsBase    = 12;
    static constexpr uint32_t  kDefaultPointerSize  = sizeof (Word);
    static constexpr int       kBitsPerByte         = 8;
    static constexpr uint32_t  kMaxBitFieldSize     = 64;

    //  Nested scopes past this depth are left out. C requires a compiler to
    //  accept 127 nested blocks.
    static constexpr int       kMaxScopeDepth       = 160;

    //  A function built from an inlined call inside another function counts
    //  as this many scopes, since it uses that much more of the stack.
    static constexpr int       kFunctionScopeDepth  = 4;

    //  A type past this depth of nested GetType calls is filled later from
    //  m_deferredTypes, so a chain of types of any length loads.
    static constexpr int       kMaxTypeDepth        = 32;

    //  Attributes such as DW_FORM_flag_present have no bytes in the file. A
    //  unit with more of them than this per byte is not decoded.
    static constexpr size_t    kMaxEmptyPerByte     = 8;

    struct Die
    {
        uint64_t                                          offset   = 0;
        uint32_t                                          tag      = 0;
        int                                               parent   = -1;
        int                                               unit     = -1;
        std::vector<int>                                  children;
        std::vector<std::pair<uint32_t, DwarfFormValue>>  attributes;
    };

    struct Unit
    {
        uint64_t          offset         = 0;
        Byte              addressSize    = 0;
        uint64_t          strOffsetsBase = kDefaultStrBase;
        uint64_t          addrBase       = kDefaultAddrBase;
        uint64_t          rnglistsBase   = kDefaultListsBase;
        uint64_t          loclistsBase   = kDefaultListsBase;
        uint32_t          lowPc          = 0;
        int               root           = -1;
        int               info           = -1;
        std::vector<int>  fileIds;
    };

    explicit DwarfInfoReader (const DwarfSections & sections) : m_sections (sections) {}

    HRESULT  ReadUnits        (std::string & error);
    HRESULT  ReadUnitDies     (ByteCursor & cursor, size_t end, Unit & unit, const DwarfAbbrev & abbrev, std::string & error);
    HRESULT  SetUpUnit        (Unit & unit, std::string & error);
    void     ReadLineTable    (Unit & unit, uint64_t offset);
    void     BuildUnit        (int unitIndex);
    void     BuildScope       (int die, int block, std::vector<int> * parameters);
    void     AddRemovedLocals (int die, int block, std::vector<int> * parameters);
    int      BuildFunction    (int die);
    int      BuildVariable    (int die, CVariableScope scope);
    int      BuildInlinedCall (int die);
    int      GetType          (int die);
    void     BuildType        (int die);
    void     FillType         (int die, CType & type);
    void     FillArray        (int die, CType & type);
    void     FillMembers      (int die, CType & type);
    void     FillParameters   (int die, CType & type);
    void     FillEnumerators  (int die, CType & type);

    const DwarfFormValue        * FindAttribute   (int die, uint32_t attribute, bool followOrigin = true, int * foundOn = nullptr) const;
    int                           GetReference    (int die, uint32_t attribute, bool followOrigin = true) const;
    std::string                   GetName         (int die) const;
    uint64_t                      GetUnsigned     (int die, uint32_t attribute, uint64_t fallback, bool followOrigin = true) const;
    bool                          HasFlag         (int die, uint32_t attribute) const;
    int                           GetFileId       (int die, uint32_t attribute) const;
    uint32_t                      GetTypeSize     (int type) const;
    uint32_t                      CapSize         (int die, uint64_t size, uint32_t limit);
    void                          ReadRanges      (int die, std::vector<CAddressRange> & out);
    void                          ReadRangeList   (const Unit & unit, uint64_t offset, std::vector<CAddressRange> & out);
    void                          ReadLocation    (int die, CVariableLocation & out);
    void                          Skip            (int die, std::string_view what);
    DwarfExpressionEnvironment    MakeEnvironment (const Unit & unit) const;
    bool                          TryGetBaseType  (const Unit & unit, uint64_t unitOffset, uint32_t & byteSize, bool & isSigned) const;

    const DwarfSections                    & m_sections;
    std::vector<Die>                         m_dies;
    std::unordered_map<uint64_t, int>        m_dieAtOffset;
    std::vector<Unit>                        m_units;
    std::map<uint64_t, DwarfAbbrev>          m_abbrevs;
    std::unordered_map<int, int>             m_typeOfDie;
    std::unordered_map<int, int>             m_functionOfDie;
    std::unordered_map<std::string, int>     m_fileIds;
    std::vector<int>                         m_deferredTypes;
    int                                      m_typeDepth  = 0;
    int                                      m_scopeDepth = 0;
    CDebugInfo                               m_info;
};
