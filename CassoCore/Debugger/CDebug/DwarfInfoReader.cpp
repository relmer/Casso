#include "Pch.h"

#include "Debugger/CDebug/ByteCursor.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfInfoReader.h"
#include "Debugger/CDebug/DwarfLineProgram.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "Debugger/CDebug/ElfImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfInfoReader::Read (const ElfImage & elf, CDebugInfo & out, std::string & error)
{
    DwarfSections  sections;



    DwarfSections::FromElf (elf, sections);
    return Read (sections, out, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  Every unit's DIEs, then the C view of each unit.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfInfoReader::Read (
    const DwarfSections  & sections,
    CDebugInfo           & out,
    std::string          & error)
{
    HRESULT          hr       = S_OK;
    DwarfInfoReader  reader (sections);
    bool             hasInfo  = !sections.info.empty();



    CBRF (hasInfo, error = "The image has no DWARF debug info (.debug_info).");

    hr = reader.ReadUnits (error);
    CHR (hr);

    for (size_t i = 0; i < reader.m_units.size(); i++)
    {
        reader.BuildUnit ((int) i);
    }

    out = std::move (reader.m_info);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadUnits
//
//  The unit headers and DIE trees. A unit of another version or type, or one
//  whose DIEs cannot be decoded, is skipped and listed; the rest load. A
//  unit header that runs past the section fails, since the units after it
//  cannot be found.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfInfoReader::ReadUnits (std::string & error)
{
    HRESULT      hr           = S_OK;
    ByteCursor   cursor (m_sections.info);
    ByteCursor   unitCursor;
    Unit         unit;
    uint32_t     length       = 0;
    uint16_t     version      = 0;
    Byte         unitType     = 0;
    uint64_t     abbrevOffset = 0;
    size_t       end          = 0;
    size_t       dieCount     = 0;
    bool         isCut        = false;
    bool         fits         = false;
    std::string  unitError;



    while (!cursor.IsAtEnd())
    {
        unit        = Unit();
        unit.offset = cursor.GetOffset();
        length      = cursor.ReadU32();
        end         = cursor.GetOffset() + length;
        fits        = end <= m_sections.info.size();
        isCut       = cursor.HasFailed();

        CBRF (!isCut && fits,              error = std::format ("The unit at {:#x} runs past the end of .debug_info.", unit.offset));
        CBRF (length != kDwarf64Escape,    error = "The 64-bit DWARF format is not supported.");

        //  A read past the end of the unit fails unitCursor, not cursor, so
        //  the units after it load.
        unitCursor = ByteCursor (m_sections.info.first (end), cursor.GetOffset());
        cursor.SetOffset (end);

        version          = unitCursor.ReadU16();
        unitType         = unitCursor.ReadU8();
        unit.addressSize = unitCursor.ReadU8();
        abbrevOffset     = unitCursor.ReadU32();

        if (version != kVersion || unitType != DW_UT_compile)
        {
            m_info.skippedItems.push_back (std::format ("Unit at {:#x}: DWARF version {}, unit type {} is not read.", unit.offset, version, unitType));
            continue;
        }

        if (!m_abbrevs.contains (abbrevOffset))
        {
            hr = DwarfAbbrev::Parse (m_sections.abbrev, abbrevOffset, m_abbrevs[abbrevOffset], error);
            CHR (hr);
        }

        dieCount = m_dies.size();
        m_units.push_back (unit);

        hr = ReadUnitDies (unitCursor, end, m_units.back(), m_abbrevs[abbrevOffset], unitError);

        if (FAILED (hr))
        {
            for (size_t i = dieCount; i < m_dies.size(); i++)
            {
                m_dieAtOffset.erase (m_dies[i].offset);
            }

            m_dies.resize (dieCount);
            m_units.pop_back();
            m_info.skippedItems.push_back (std::format ("Unit at {:#x}: {}", unit.offset, unitError));
            hr = S_OK;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadUnitDies
//
//  One unit's DIEs, each with its attribute values and its place in the tree.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfInfoReader::ReadUnitDies (
    ByteCursor         & cursor,
    size_t               end,
    Unit               & unit,
    const DwarfAbbrev  & abbrev,
    std::string        & error)
{
    HRESULT                    hr        = S_OK;
    std::vector<int>           parents;
    const DwarfAbbreviation  * entry     = nullptr;
    DwarfFormValue             value;
    Die                        die;
    uint64_t                   offset    = 0;
    uint64_t                   code      = 0;
    size_t                     valueAt   = 0;
    size_t                     empty     = 0;
    size_t                     maxEmpty  = (end - (size_t) unit.offset) * kMaxEmptyPerByte;
    int                        index     = 0;
    int                        unitIndex = (int) m_units.size() - 1;
    bool                       isCut     = false;



    while (cursor.GetOffset() < end)
    {
        offset = cursor.GetOffset();
        code   = cursor.ReadUleb128();
        isCut  = cursor.HasFailed();
        CBRF (!isCut, error = std::format ("DIE at {:#x} runs past the end of its unit.", offset));

        if (code == 0)
        {
            if (!parents.empty())
            {
                parents.pop_back();
            }

            continue;
        }

        entry = abbrev.Find (code);
        CBRF (entry != nullptr, error = std::format ("DIE at {:#x} has abbreviation code {}, which is not in its table.", offset, code));

        die        = Die();
        die.offset = offset;
        die.tag    = entry->tag;
        die.unit   = unitIndex;
        die.parent = parents.empty() ? -1 : parents.back();

        for (const DwarfAttributeSpec & spec : entry->attributes)
        {
            valueAt = cursor.GetOffset();
            hr      = DwarfAbbrev::ReadValue (cursor, spec, unit.offset, unit.addressSize, value, error);
            CHR (hr);

            empty += cursor.GetOffset() == valueAt ? 1 : 0;
            CBRF (empty <= maxEmpty, error = "Its DIEs have too many attributes that take no bytes.");

            die.attributes.emplace_back (spec.attribute, value);
        }

        index = (int) m_dies.size();
        m_dieAtOffset[offset] = index;

        if (die.parent >= 0)
        {
            m_dies[die.parent].children.push_back (index);
        }
        else if (unit.root < 0)
        {
            unit.root = index;
        }

        m_dies.push_back (std::move (die));

        if (entry->hasChildren)
        {
            parents.push_back (index);
        }
    }

    CBRF (unit.root >= 0, error = "The unit has no DIEs.");

    hr = SetUpUnit (unit, error);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetUpUnit
//
//  The unit DIE's table bases and low_pc, its line table, and its entry in
//  CDebugInfo::units.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfInfoReader::SetUpUnit (Unit & unit, std::string & error)
{
    HRESULT                 hr      = S_OK;
    const DwarfFormValue  * value   = nullptr;
    CCompilationUnit        info;
    std::string             text;



    unit.strOffsetsBase = GetUnsigned (unit.root, DW_AT_str_offsets_base, kDefaultStrBase);
    unit.addrBase       = GetUnsigned (unit.root, DW_AT_addr_base,        kDefaultAddrBase);
    unit.rnglistsBase   = GetUnsigned (unit.root, DW_AT_rnglists_base,    kDefaultListsBase);
    unit.loclistsBase   = GetUnsigned (unit.root, DW_AT_loclists_base,    kDefaultListsBase);

    value = FindAttribute (unit.root, DW_AT_low_pc);

    if (value != nullptr)
    {
        hr = m_sections.ResolveAddress (*value, unit.addrBase, unit.addressSize, unit.lowPc);
        CHRF (hr, error = "The unit's low_pc refers to an address that is not in .debug_addr.");
    }

    value = FindAttribute (unit.root, DW_AT_stmt_list);

    if (value != nullptr)
    {
        ReadLineTable (unit, value->unsignedValue);
    }

    info.name = GetName (unit.root);
    value     = FindAttribute (unit.root, DW_AT_comp_dir);

    if (value != nullptr)
    {
        hr = m_sections.ResolveString (*value, unit.strOffsetsBase, text);
        IGNORE_RETURN_VALUE (hr, S_OK);
        info.directory = text;
    }

    value = FindAttribute (unit.root, DW_AT_producer);

    if (value != nullptr)
    {
        text.clear();
        hr = m_sections.ResolveString (*value, unit.strOffsetsBase, text);
        IGNORE_RETURN_VALUE (hr, S_OK);
        info.producer = text;
    }

    info.file = unit.fileIds.empty() ? -1 : unit.fileIds[0];
    unit.info = (int) m_info.units.size();
    m_info.units.push_back (std::move (info));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadLineTable
//
//  The unit's line program: its files become CDebugInfo file ids, shared
//  across units by path, and its rows go to CDebugInfo::lines. A line program
//  that cannot be read is listed and the unit loads without lines.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::ReadLineTable (Unit & unit, uint64_t offset)
{
    HRESULT           hr      = S_OK;
    DwarfLineProgram  program;
    std::string       error;
    CLineRow          row;
    int               id      = 0;



    hr = DwarfLineProgram::Parse (m_sections, offset, program, error);

    if (FAILED (hr))
    {
        m_info.skippedItems.push_back (std::format ("Line program at {:#x}: {}", offset, error));
        return;
    }

    for (const DwarfLineFile & file : program.GetFiles())
    {
        if (m_fileIds.contains (file.path))
        {
            id = m_fileIds[file.path];

            if (m_info.fileMd5s[id].empty())
            {
                m_info.fileMd5s[id] = file.md5;
            }
        }
        else
        {
            id = (int) m_info.files.size();
            m_info.files.push_back (file.path);
            m_info.fileMd5s.push_back (file.md5);
            m_fileIds[file.path] = id;
        }

        unit.fileIds.push_back (id);
    }

    for (const DwarfLineRow & source : program.GetRows())
    {
        row               = CLineRow();
        row.address       = source.address;
        row.file          = source.file < unit.fileIds.size() ? unit.fileIds[source.file] : -1;
        row.line          = source.line;
        row.column        = source.column;
        row.isStatement   = source.isStatement;
        row.isEndSequence = source.isEndSequence;
        m_info.lines.push_back (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildUnit
//
//  The unit DIE's children: functions, globals and file statics, and types.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::BuildUnit (int unitIndex)
{
    int   root       = m_units[unitIndex].root;
    int   info       = m_units[unitIndex].info;
    int   id         = -1;
    bool  isExternal = false;



    ReadRanges (root, m_info.units[info].ranges);

    for (int child : m_dies[root].children)
    {
        switch (m_dies[child].tag)
        {
            case DW_TAG_subprogram:
                id = BuildFunction (child);
                m_info.units[info].functions.push_back (id);
                break;

            case DW_TAG_variable:
                isExternal = HasFlag (child, DW_AT_external);
                id         = BuildVariable (child, isExternal ? CVariableScope::Global : CVariableScope::FileStatic);

                if (id >= 0)
                {
                    m_info.units[info].globals.push_back (id);
                }

                break;

            case DW_TAG_base_type:
            case DW_TAG_typedef:
            case DW_TAG_const_type:
            case DW_TAG_volatile_type:
            case DW_TAG_pointer_type:
            case DW_TAG_subroutine_type:
            case DW_TAG_array_type:
            case DW_TAG_enumeration_type:
            case DW_TAG_structure_type:
            case DW_TAG_union_type:
            case DW_TAG_restrict_type:
            case DW_TAG_atomic_type:
                GetType (child);
                break;

            default:
                //  A tag outside this set: an Unsupported type, listed once.
                GetType (child);
                break;
        }
    }

    for (const auto & [die, type] : m_typeOfDie)
    {
        if (m_dies[die].unit == unitIndex)
        {
            m_info.units[info].types.push_back (type);
        }
    }

    std::sort (m_info.units[info].types.begin(), m_info.units[info].types.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildFunction
//
//  A subprogram. An out-of-line copy of an inline function takes its name,
//  type, and declaration from its abstract origin; the abstract function
//  itself, with no code, is a CFunction with no ranges, which inlined calls
//  refer to.
//
////////////////////////////////////////////////////////////////////////////////

int DwarfInfoReader::BuildFunction (int die)
{
    HRESULT                 hr        = S_OK;
    CFunction               function;
    CBlock                  block;
    const DwarfFormValue  * frameBase = nullptr;
    std::string             error;
    int                     id        = -1;
    int                     blockId   = -1;
    int                     typeDie   = GetReference (die, DW_AT_type);
    std::vector<int>        parameters;



    if (m_functionOfDie.contains (die))
    {
        return m_functionOfDie[die];
    }

    function.name       = GetName (die);
    function.unit       = m_units[m_dies[die].unit].info;
    function.file       = GetFileId (die, DW_AT_decl_file);
    function.line       = (uint32_t) GetUnsigned (die, DW_AT_decl_line, 0);
    function.type       = typeDie >= 0 ? GetType (typeDie) : -1;
    function.isExternal = HasFlag (die, DW_AT_external);
    ReadRanges (die, function.ranges);

    frameBase = FindAttribute (die, DW_AT_frame_base, false);

    if (frameBase != nullptr && frameBase->kind == DwarfValueKind::Block)
    {
        hr = DwarfLocation::Reduce (frameBase->block, MakeEnvironment (m_units[m_dies[die].unit]), function.frameBase, error);

        if (FAILED (hr))
        {
            Skip (die, std::format ("the frame base of {}: {}", function.name, error));
        }
    }

    blockId      = (int) m_info.blocks.size();
    block.ranges = function.ranges;
    m_info.blocks.push_back (block);

    function.block = blockId;
    id             = (int) m_info.functions.size();
    m_info.functions.push_back (std::move (function));
    m_functionOfDie[die] = id;

    m_scopeDepth += kFunctionScopeDepth;
    BuildScope (die, blockId, &parameters);
    m_scopeDepth -= kFunctionScopeDepth;

    m_info.functions[id].parameters = std::move (parameters);

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildScope
//
//  The children of a function, inlined call, or lexical block into `block`:
//  parameters (when the scope has them), locals, nested blocks, inlined
//  calls, and local types. Call sites and labels are not part of the C view.
//  A scope past kMaxScopeDepth is left empty and listed.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::BuildScope (int die, int block, std::vector<int> * parameters)
{
    CBlock  child;
    int     id      = -1;
    int     childId = -1;



    if (m_scopeDepth >= kMaxScopeDepth)
    {
        Skip (die, "its scope is nested too deep, so what is in it is left out");
        return;
    }

    m_scopeDepth++;

    for (int c : m_dies[die].children)
    {
        switch (m_dies[c].tag)
        {
            case DW_TAG_formal_parameter:
                id = BuildVariable (c, CVariableScope::Parameter);

                if (id >= 0 && parameters != nullptr)
                {
                    parameters->push_back (id);
                }

                break;

            case DW_TAG_variable:
                id = BuildVariable (c, CVariableScope::Local);

                if (id >= 0)
                {
                    m_info.blocks[block].variables.push_back (id);
                }

                break;

            case DW_TAG_lexical_block:
                child   = CBlock();
                ReadRanges (c, child.ranges);
                childId = (int) m_info.blocks.size();
                m_info.blocks.push_back (child);
                m_info.blocks[block].blocks.push_back (childId);
                BuildScope (c, childId, nullptr);
                break;

            case DW_TAG_inlined_subroutine:
                id = BuildInlinedCall (c);
                m_info.blocks[block].inlinedCalls.push_back (id);
                break;

            case DW_TAG_call_site:
            case DW_TAG_call_site_parameter:
            case DW_TAG_label:
            case DW_TAG_unspecified_parameters:
                break;

            case DW_TAG_base_type:
            case DW_TAG_typedef:
            case DW_TAG_const_type:
            case DW_TAG_volatile_type:
            case DW_TAG_pointer_type:
            case DW_TAG_subroutine_type:
            case DW_TAG_array_type:
            case DW_TAG_enumeration_type:
            case DW_TAG_structure_type:
            case DW_TAG_union_type:
                GetType (c);
                break;

            default:
                GetType (c);
                break;
        }
    }

    AddRemovedLocals (die, block, parameters);
    m_scopeDepth--;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddRemovedLocals
//
//  A concrete scope (an inlined call, or a block inside one) lists only the
//  parameters and locals that still have a DIE. Each one of its abstract
//  origin with no concrete DIE was removed by the optimizer; it is added
//  from the abstract DIE with no location, so it reads "optimized out".
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::AddRemovedLocals (int die, int block, std::vector<int> * parameters)
{
    int            origin = GetReference (die, DW_AT_abstract_origin, false);
    std::set<int>  concrete;
    int            id     = -1;



    if (origin < 0)
    {
        return;
    }

    for (int c : m_dies[die].children)
    {
        concrete.insert (GetReference (c, DW_AT_abstract_origin, false));
    }

    for (int c : m_dies[origin].children)
    {
        bool  isParameter = m_dies[c].tag == DW_TAG_formal_parameter && parameters != nullptr;
        bool  isVariable  = m_dies[c].tag == DW_TAG_variable;



        if (concrete.contains (c) || (!isParameter && !isVariable))
        {
            continue;
        }

        id = BuildVariable (c, isParameter ? CVariableScope::Parameter : CVariableScope::Local);

        if (id < 0)
        {
            continue;
        }

        if (isParameter)
        {
            parameters->push_back (id);
        }
        else
        {
            m_info.blocks[block].variables.push_back (id);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildInlinedCall
//
//  An inlined subroutine: the abstract function, the call's file and line,
//  and a block for the inlined body.
//
////////////////////////////////////////////////////////////////////////////////

int DwarfInfoReader::BuildInlinedCall (int die)
{
    CInlinedCall      call;
    CBlock            block;
    int               origin     = GetReference (die, DW_AT_abstract_origin, false);
    int               id         = -1;
    int               blockId    = -1;
    std::vector<int>  parameters;



    call.function   = origin >= 0 ? BuildFunction (origin) : -1;
    call.callFile   = GetFileId (die, DW_AT_call_file);
    call.callLine   = (uint32_t) GetUnsigned (die, DW_AT_call_line,   0, false);
    call.callColumn = (uint32_t) GetUnsigned (die, DW_AT_call_column, 0, false);
    ReadRanges (die, call.ranges);

    block.ranges = call.ranges;
    blockId      = (int) m_info.blocks.size();
    m_info.blocks.push_back (block);
    call.block   = blockId;

    id = (int) m_info.inlinedCalls.size();
    m_info.inlinedCalls.push_back (std::move (call));

    BuildScope (die, blockId, &parameters);
    m_info.inlinedCalls[id].parameters = std::move (parameters);

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildVariable
//
//  A parameter or variable: name, type, and declaration from the DIE or its
//  abstract origin, and the location from the DIE itself. A declaration
//  without a location, such as an extern, is not built.
//
////////////////////////////////////////////////////////////////////////////////

int DwarfInfoReader::BuildVariable (int die, CVariableScope scope)
{
    CVariable  variable;
    int        typeDie     = GetReference (die, DW_AT_type);
    bool       hasLocation = FindAttribute (die, DW_AT_location, false) != nullptr;
    bool       hasConstant = FindAttribute (die, DW_AT_const_value, false) != nullptr;
    bool       isDeclared  = HasFlag (die, DW_AT_declaration);



    if (isDeclared && !hasLocation && !hasConstant)
    {
        return -1;
    }

    variable.name  = GetName (die);
    variable.type  = typeDie >= 0 ? GetType (typeDie) : -1;
    variable.file  = GetFileId (die, DW_AT_decl_file);
    variable.line  = (uint32_t) GetUnsigned (die, DW_AT_decl_line, 0);
    variable.unit  = m_units[m_dies[die].unit].info;
    variable.scope = scope;
    ReadLocation (die, variable.location);

    m_info.variables.push_back (std::move (variable));
    return (int) m_info.variables.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadLocation
//
//  DW_AT_location as an expression or a location list, or DW_AT_const_value
//  as a constant. A location that cannot be decoded becomes NotAvailable with
//  the reason, and is listed.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::ReadLocation (int die, CVariableLocation & out)
{
    HRESULT                       hr       = S_OK;
    const Unit                  & unit     = m_units[m_dies[die].unit];
    const DwarfFormValue        * value    = FindAttribute (die, DW_AT_location, false);
    const DwarfFormValue        * constant = FindAttribute (die, DW_AT_const_value, false);
    DwarfExpressionEnvironment    env      = MakeEnvironment (unit);
    CLocationPiece                piece;
    uint64_t                      offset   = 0;
    std::string                   error;



    out = CVariableLocation();

    if (value == nullptr && constant != nullptr)
    {
        piece.kind     = CPieceKind::Constant;
        piece.constant = constant->unsignedValue;

        for (size_t i = 0; i < constant->block.size() && i < sizeof (uint64_t); i++)
        {
            piece.constant |= (uint64_t) constant->block[i] << (i * kBitsPerByte);
        }

        out.kind = CLocationKind::Expression;
        out.expression.pieces.push_back (piece);
        return;
    }

    if (value == nullptr)
    {
        return;
    }

    if (value->kind == DwarfValueKind::Block)
    {
        out.kind = CLocationKind::Expression;
        hr       = DwarfLocation::Reduce (value->block, env, out.expression, error);
    }
    else if (value->kind == DwarfValueKind::LocationListIndex || value->kind == DwarfValueKind::SectionOffset)
    {
        out.kind = CLocationKind::List;
        offset   = value->unsignedValue;

        if (value->kind == DwarfValueKind::LocationListIndex)
        {
            hr    = m_sections.GetListOffset (m_sections.loclists, unit.loclistsBase, value->unsignedValue, offset);
            error = "Its location list index is not in .debug_loclists.";
        }

        if (SUCCEEDED (hr))
        {
            hr = DwarfLocation::ReadLocationList (offset, unit.lowPc, env, out.list, error);
        }
    }
    else
    {
        hr    = E_FAIL;
        error = std::format ("Its location has DWARF form {:#x}.", value->form);
    }

    if (FAILED (hr))
    {
        Skip (die, std::format ("the location of {}: {}", GetName (die), error));

        piece        = CLocationPiece();
        piece.kind   = CPieceKind::NotAvailable;
        piece.reason = error;
        out          = CVariableLocation();
        out.kind     = CLocationKind::Expression;
        out.expression.pieces.push_back (piece);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetType
//
//  The CType for a type DIE, built once. The id is stored in m_typeOfDie before the
//  members are filled, so a struct that points to itself resolves. Past
//  kMaxTypeDepth the type is filled later, by the outermost call.
//
////////////////////////////////////////////////////////////////////////////////

int DwarfInfoReader::GetType (int die)
{
    int  id       = -1;
    int  deferred = -1;



    if (m_typeOfDie.contains (die))
    {
        return m_typeOfDie[die];
    }

    id               = (int) m_info.types.size();
    m_typeOfDie[die] = id;
    m_info.types.push_back (CType());

    if (m_typeDepth >= kMaxTypeDepth)
    {
        m_deferredTypes.push_back (die);
        return id;
    }

    BuildType (die);

    while (m_typeDepth == 0 && !m_deferredTypes.empty())
    {
        deferred = m_deferredTypes.back();
        m_deferredTypes.pop_back();
        BuildType (deferred);
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildType
//
//  Fills the placeholder GetType added for a type DIE.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::BuildType (int die)
{
    CType  type;



    m_typeDepth++;
    FillType (die, type);
    m_typeDepth--;

    m_info.types[m_typeOfDie[die]] = std::move (type);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FillType
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::FillType (int die, CType & type)
{
    int       target   = GetReference (die, DW_AT_type);
    uint64_t  encoding = 0;



    type.name     = GetName (die);
    type.byteSize = CapSize (die, GetUnsigned (die, DW_AT_byte_size, 0), CValueBytes::kMaxSize);
    type.target   = target >= 0 ? GetType (target) : -1;
    type.dwarfTag = m_dies[die].tag;

    switch (m_dies[die].tag)
    {
        case DW_TAG_base_type:
            type.kind     = CType::Kind::Base;
            encoding      = GetUnsigned (die, DW_AT_encoding, 0);
            type.encoding = encoding == DW_ATE_signed        ? CBaseEncoding::Signed       :
                            encoding == DW_ATE_unsigned      ? CBaseEncoding::Unsigned     :
                            encoding == DW_ATE_signed_char   ? CBaseEncoding::SignedChar   :
                            encoding == DW_ATE_unsigned_char ? CBaseEncoding::UnsignedChar :
                            encoding == DW_ATE_boolean       ? CBaseEncoding::Boolean      :
                            encoding == DW_ATE_float         ? CBaseEncoding::Float        :
                            encoding == DW_ATE_address       ? CBaseEncoding::Address      :
                                                               CBaseEncoding::None;
            break;

        case DW_TAG_typedef:
            type.kind = CType::Kind::Typedef;
            break;

        case DW_TAG_const_type:
            type.kind = CType::Kind::Const;
            break;

        case DW_TAG_volatile_type:
            type.kind = CType::Kind::Volatile;
            break;

        case DW_TAG_restrict_type:
        case DW_TAG_atomic_type:
            //  Read and written as the type it qualifies.
            type.kind = CType::Kind::Typedef;
            break;

        case DW_TAG_pointer_type:
            type.kind     = CType::Kind::Pointer;
            type.byteSize = type.byteSize != 0 ? type.byteSize : kDefaultPointerSize;
            break;

        case DW_TAG_subroutine_type:
            type.kind = CType::Kind::Function;
            FillParameters (die, type);
            break;

        case DW_TAG_array_type:
            type.kind = CType::Kind::Array;
            FillArray (die, type);
            break;

        case DW_TAG_enumeration_type:
            type.kind = CType::Kind::Enum;
            FillEnumerators (die, type);
            break;

        case DW_TAG_structure_type:
        case DW_TAG_union_type:
            type.kind = m_dies[die].tag == DW_TAG_structure_type ? CType::Kind::Struct : CType::Kind::Union;
            FillMembers (die, type);
            break;

        default:
            type.kind = CType::Kind::Unsupported;
            Skip (die, std::format ("{} has a tag that is not read, so its value reads as raw bytes", type.name.empty() ? std::string ("(unnamed)") : type.name));
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FillParameters
//
//  A function type's parameter types, and whether it ends in "...".
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::FillParameters (int die, CType & type)
{
    int  parameterType = -1;



    for (int c : m_dies[die].children)
    {
        if (m_dies[c].tag == DW_TAG_unspecified_parameters)
        {
            type.isVariadic = true;
            continue;
        }

        if (m_dies[c].tag != DW_TAG_formal_parameter)
        {
            continue;
        }

        parameterType = GetReference (c, DW_AT_type);
        type.parameterTypes.push_back (parameterType >= 0 ? GetType (parameterType) : -1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FillEnumerators
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::FillEnumerators (int die, CType & type)
{
    const DwarfFormValue  * value = nullptr;
    CEnumerator             enumerator;



    for (int c : m_dies[die].children)
    {
        if (m_dies[c].tag != DW_TAG_enumerator)
        {
            continue;
        }

        value            = FindAttribute (c, DW_AT_const_value, false);
        enumerator.name  = GetName (c);
        enumerator.value = value != nullptr ? value->signedValue : 0;
        type.enumerators.push_back (enumerator);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FillArray
//
//  One dimension per subrange, from DW_AT_count or DW_AT_upper_bound + 1, and
//  the byte size from the element size when the DIE has no byte size.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::FillArray (int die, CType & type)
{
    uint32_t  count    = 0;
    uint64_t  elements = 1;
    bool      hasCount = false;
    bool      hasBound = false;



    for (int c : m_dies[die].children)
    {
        if (m_dies[c].tag != DW_TAG_subrange_type)
        {
            continue;
        }

        hasCount = FindAttribute (c, DW_AT_count, false) != nullptr;
        hasBound = FindAttribute (c, DW_AT_upper_bound, false) != nullptr;
        count    = hasCount ? (uint32_t) GetUnsigned (c, DW_AT_count, 0, false)           :
                   hasBound ? (uint32_t) GetUnsigned (c, DW_AT_upper_bound, 0, false) + 1 :
                              0;

        count    = CapSize (die, count, CValueBytes::kMaxSize);
        elements = std::min (elements * count, (uint64_t) CValueBytes::kMaxSize + 1);
        type.dimensions.push_back (count);
    }

    if (type.byteSize == 0)
    {
        type.byteSize = CapSize (die, elements * GetTypeSize (type.target), CValueBytes::kMaxSize);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FillMembers
//
//  A struct's or union's members. A bit field's DW_AT_data_bit_offset counts
//  from the start of the struct; it is split into a byte offset and a bit
//  offset within that byte.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::FillMembers (int die, CType & type)
{
    CMember                 member;
    ByteCursor              cursor;
    const DwarfFormValue  * location   = nullptr;
    const DwarfFormValue  * bitOffset  = nullptr;
    int                     memberType = -1;



    for (int c : m_dies[die].children)
    {
        if (m_dies[c].tag != DW_TAG_member)
        {
            continue;
        }

        member         = CMember();
        member.name    = GetName (c);
        memberType     = GetReference (c, DW_AT_type);
        member.type    = memberType >= 0 ? GetType (memberType) : -1;
        member.bitSize = CapSize (c, GetUnsigned (c, DW_AT_bit_size, 0, false), kMaxBitFieldSize);
        location       = FindAttribute (c, DW_AT_data_member_location, false);
        bitOffset      = FindAttribute (c, DW_AT_data_bit_offset, false);

        if (location != nullptr && location->kind == DwarfValueKind::Block)
        {
            //  An expression, which for C is DW_OP_plus_uconst and the offset.
            cursor = ByteCursor (location->block);

            if (cursor.ReadU8() == DW_OP_plus_uconst)
            {
                member.offset = (uint32_t) cursor.ReadUleb128();
            }
        }
        else if (location != nullptr)
        {
            member.offset = (uint32_t) location->unsignedValue;
        }

        if (bitOffset != nullptr)
        {
            member.offset    = (uint32_t) (bitOffset->unsignedValue / kBitsPerByte);
            member.bitOffset = (uint32_t) (bitOffset->unsignedValue % kBitsPerByte);
        }

        type.members.push_back (std::move (member));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTypeSize
//
//  A type's byte size, through typedefs and qualifiers.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DwarfInfoReader::GetTypeSize (int type) const
{
    int   hops         = 0;
    int   count        = (int) m_info.types.size();
    bool  isWrapper    = false;



    while (type >= 0 && type < count && hops < count)
    {
        isWrapper = m_info.types[type].kind == CType::Kind::Typedef ||
                    m_info.types[type].kind == CType::Kind::Const   ||
                    m_info.types[type].kind == CType::Kind::Volatile;

        if (m_info.types[type].byteSize != 0 || !isWrapper)
        {
            return m_info.types[type].byteSize;
        }

        type = m_info.types[type].target;
        hops++;
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapSize
//
//  A size or count from the file, at most `limit`: the address space for a
//  type, 64 bits for a bit field. A larger one is listed.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DwarfInfoReader::CapSize (int die, uint64_t size, uint32_t limit)
{
    if (size > limit)
    {
        Skip (die, std::format ("its size of {} is read as {}, the largest there can be", size, limit));
        return limit;
    }

    return (uint32_t) size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadRanges
//
//  A DIE's code ranges from low_pc and high_pc, where high_pc in a constant
//  form is a length, or from DW_AT_ranges.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::ReadRanges (int die, std::vector<CAddressRange> & out)
{
    HRESULT                 hr         = S_OK;
    const Unit            & unit       = m_units[m_dies[die].unit];
    const DwarfFormValue  * low        = FindAttribute (die, DW_AT_low_pc, false);
    const DwarfFormValue  * high       = FindAttribute (die, DW_AT_high_pc, false);
    const DwarfFormValue  * ranges     = FindAttribute (die, DW_AT_ranges, false);
    CAddressRange           range;
    uint64_t                offset     = 0;
    bool                    isHighAddr = false;



    out.clear();

    if (low != nullptr && high != nullptr)
    {
        isHighAddr = high->kind == DwarfValueKind::Address || high->kind == DwarfValueKind::AddressIndex;
        hr         = m_sections.ResolveAddress (*low, unit.addrBase, unit.addressSize, range.begin);
        range.end  = range.begin + (uint32_t) high->unsignedValue;

        if (SUCCEEDED (hr) && isHighAddr)
        {
            hr = m_sections.ResolveAddress (*high, unit.addrBase, unit.addressSize, range.end);
        }

        if (FAILED (hr))
        {
            Skip (die, "its address range has an address index that is not in .debug_addr");
            return;
        }

        out.push_back (range);
        return;
    }

    if (ranges == nullptr)
    {
        return;
    }

    offset = ranges->unsignedValue;

    if (ranges->kind == DwarfValueKind::RangeListIndex)
    {
        hr = m_sections.GetListOffset (m_sections.rnglists, unit.rnglistsBase, ranges->unsignedValue, offset);
    }

    if (FAILED (hr))
    {
        Skip (die, "its range list index is not in .debug_rnglists");
        return;
    }

    ReadRangeList (unit, offset, out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadRangeList
//
//  A DWARF 5 range list. An entry kind outside DWARF 5's list, or one that
//  cannot be read, ends it and is listed.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::ReadRangeList (const Unit & unit, uint64_t offset, std::vector<CAddressRange> & out)
{
    HRESULT        hr      = S_OK;
    ByteCursor     cursor (m_sections.rnglists, (size_t) offset);
    CAddressRange  range;
    uint32_t       base    = unit.lowPc;
    uint8_t        kind    = 0;
    bool           isEnd   = false;
    bool           isRange = false;
    bool           isCut   = cursor.HasFailed();



    while (!isEnd && !isCut)
    {
        kind    = cursor.ReadU8();
        isRange = true;
        range   = CAddressRange();

        switch (kind)
        {
            case DW_RLE_end_of_list:
                isEnd   = true;
                isRange = false;
                break;

            case DW_RLE_base_addressx:
                hr      = m_sections.GetAddressByIndex (cursor.ReadUleb128(), unit.addrBase, unit.addressSize, base);
                isRange = false;
                break;

            case DW_RLE_startx_endx:
                hr = m_sections.GetAddressByIndex (cursor.ReadUleb128(), unit.addrBase, unit.addressSize, range.begin);

                if (SUCCEEDED (hr))
                {
                    hr = m_sections.GetAddressByIndex (cursor.ReadUleb128(), unit.addrBase, unit.addressSize, range.end);
                }

                break;

            case DW_RLE_startx_length:
                hr        = m_sections.GetAddressByIndex (cursor.ReadUleb128(), unit.addrBase, unit.addressSize, range.begin);
                range.end = range.begin + (uint32_t) cursor.ReadUleb128();
                break;

            case DW_RLE_offset_pair:
                range.begin = base + (uint32_t) cursor.ReadUleb128();
                range.end   = base + (uint32_t) cursor.ReadUleb128();
                break;

            case DW_RLE_base_address:
                base    = (uint32_t) cursor.ReadUnsigned (unit.addressSize);
                isRange = false;
                break;

            case DW_RLE_start_end:
                range.begin = (uint32_t) cursor.ReadUnsigned (unit.addressSize);
                range.end   = (uint32_t) cursor.ReadUnsigned (unit.addressSize);
                break;

            case DW_RLE_start_length:
                range.begin = (uint32_t) cursor.ReadUnsigned (unit.addressSize);
                range.end   = range.begin + (uint32_t) cursor.ReadUleb128();
                break;

            default:
                hr = E_FAIL;
                break;
        }

        isCut = cursor.HasFailed();

        if (FAILED (hr) || isCut)
        {
            m_info.skippedItems.push_back (std::format ("Range list at {:#x}: entry kind {:#x} cannot be read.", offset, kind));
            return;
        }

        if (isRange)
        {
            out.push_back (range);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindAttribute
//
//  A DIE's value for an attribute, or with followOrigin, its abstract
//  origin's or specification's when the DIE lacks it. foundOn, when given,
//  receives the DIE the value came from.
//
////////////////////////////////////////////////////////////////////////////////

const DwarfFormValue * DwarfInfoReader::FindAttribute (int die, uint32_t attribute, bool followOrigin, int * foundOn) const
{
    constexpr int           kMaxOriginHops = 8;
    const DwarfFormValue  * origin         = nullptr;
    int                     hops           = 0;



    while (die >= 0 && hops < kMaxOriginHops)
    {
        origin = nullptr;

        for (const auto & [at, value] : m_dies[die].attributes)
        {
            if (at == attribute)
            {
                if (foundOn != nullptr)
                {
                    *foundOn = die;
                }

                return &value;
            }

            if (at == DW_AT_abstract_origin || at == DW_AT_specification)
            {
                origin = &value;
            }
        }

        if (!followOrigin || origin == nullptr || !m_dieAtOffset.contains (origin->unsignedValue))
        {
            return nullptr;
        }

        die = m_dieAtOffset.at (origin->unsignedValue);
        hops++;
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetReference
//
//  The DIE a reference attribute points to, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int DwarfInfoReader::GetReference (int die, uint32_t attribute, bool followOrigin) const
{
    const DwarfFormValue  * value = FindAttribute (die, attribute, followOrigin);



    if (value == nullptr || value->kind != DwarfValueKind::Reference || !m_dieAtOffset.contains (value->unsignedValue))
    {
        return -1;
    }

    return m_dieAtOffset.at (value->unsignedValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetName
//
////////////////////////////////////////////////////////////////////////////////

std::string DwarfInfoReader::GetName (int die) const
{
    HRESULT                 hr      = S_OK;
    int                     foundOn = die;
    const DwarfFormValue  * value   = FindAttribute (die, DW_AT_name, true, &foundOn);
    std::string             name;



    if (value != nullptr)
    {
        hr = m_sections.ResolveString (*value, m_units[m_dies[foundOn].unit].strOffsetsBase, name);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetUnsigned
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DwarfInfoReader::GetUnsigned (int die, uint32_t attribute, uint64_t fallback, bool followOrigin) const
{
    const DwarfFormValue  * value = FindAttribute (die, attribute, followOrigin);



    return value != nullptr ? value->unsignedValue : fallback;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasFlag
//
////////////////////////////////////////////////////////////////////////////////

bool DwarfInfoReader::HasFlag (int die, uint32_t attribute) const
{
    const DwarfFormValue  * value = FindAttribute (die, attribute);



    return value != nullptr && value->unsignedValue != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFileId
//
//  A file attribute's CDebugInfo file id. The index is into the line table
//  of the unit of the DIE the value came from, which for an origin in
//  another unit is that unit's.
//
////////////////////////////////////////////////////////////////////////////////

int DwarfInfoReader::GetFileId (int die, uint32_t attribute) const
{
    int                     foundOn = die;
    const DwarfFormValue  * value   = FindAttribute (die, attribute, true, &foundOn);
    size_t                  index   = 0;



    if (value == nullptr)
    {
        return -1;
    }

    index = (size_t) value->unsignedValue;
    return index < m_units[m_dies[foundOn].unit].fileIds.size() ? m_units[m_dies[foundOn].unit].fileIds[index] : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Skip
//
//  Adds a DIE left out of the C view to skippedItems.
//
////////////////////////////////////////////////////////////////////////////////

void DwarfInfoReader::Skip (int die, std::string_view what)
{
    m_info.skippedItems.push_back (std::format ("DIE at {:#x} (tag {:#x}): {}", m_dies[die].offset, m_dies[die].tag, what));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeEnvironment
//
////////////////////////////////////////////////////////////////////////////////

DwarfExpressionEnvironment DwarfInfoReader::MakeEnvironment (const Unit & unit) const
{
    DwarfExpressionEnvironment  env;



    env.sections    = &m_sections;
    env.addrBase    = unit.addrBase;
    env.addressSize = unit.addressSize;
    env.getBaseType = [this, unit] (uint64_t unitOffset, uint32_t & byteSize, bool & isSigned)
    {
        return TryGetBaseType (unit, unitOffset, byteSize, isSigned);
    };

    return env;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryGetBaseType
//
//  The size and signedness of the base type DIE at a unit offset, for
//  DW_OP_convert.
//
////////////////////////////////////////////////////////////////////////////////

bool DwarfInfoReader::TryGetBaseType (const Unit & unit, uint64_t unitOffset, uint32_t & byteSize, bool & isSigned) const
{
    uint64_t  offset   = DwarfAbbrev::GetReferenceOffset (unit.offset, unitOffset);
    int       die      = -1;
    uint64_t  encoding = 0;



    if (!m_dieAtOffset.contains (offset))
    {
        return false;
    }

    die = m_dieAtOffset.at (offset);

    if (m_dies[die].tag != DW_TAG_base_type)
    {
        return false;
    }

    byteSize = (uint32_t) GetUnsigned (die, DW_AT_byte_size, 0);
    encoding = GetUnsigned (die, DW_AT_encoding, 0);
    isSigned = encoding == DW_ATE_signed || encoding == DW_ATE_signed_char;
    return true;
}
