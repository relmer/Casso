#include "Pch.h"

#include "Debugger/CDebug/ByteCursor.h"
#include "Debugger/CDebug/DwarfAbbrev.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfLineProgram.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "Md5.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Parse
//
//  The line program at `offset` in .debug_line.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLineProgram::Parse (
    const DwarfSections   & sections,
    uint64_t                offset,
    DwarfLineProgram      & out,
    std::string           & error)
{
    constexpr uint32_t  kDwarf64Escape = 0xffffffff;
    HRESULT             hr             = S_OK;
    ByteCursor        cursor (sections.line, (size_t) offset);
    DwarfLineProgram  program;
    Header            header;
    uint32_t          unitLength   = cursor.ReadU32();
    size_t            end          = cursor.GetOffset() + unitLength;
    size_t            programStart = 0;
    uint32_t          headerLength = 0;
    uint16_t          version      = 0;
    bool              isCut        = cursor.HasFailed();
    bool              fitsSection  = end <= sections.line.size();
    bool              fitsUnit     = false;



    CBRF (!isCut,                      error = std::format ("Line program offset {:#x} is past the end of .debug_line.", offset));
    CBRF (unitLength != kDwarf64Escape, error = "The 64-bit DWARF format is not supported.");
    CBRF (fitsSection,                 error = std::format ("The line program at {:#x} runs past the end of .debug_line.", offset));

    //  Every read from here on ends at the end of the unit.
    cursor  = ByteCursor (sections.line.first (end), cursor.GetOffset());
    version = cursor.ReadU16();
    CBRF (version == kVersion, error = std::format ("Line program version {} is not supported. Only DWARF 5 is read.", version));

    header.addressSize = cursor.ReadU8();
    cursor.ReadU8();
    headerLength = cursor.ReadU32();
    programStart = cursor.GetOffset() + headerLength;

    hr = program.ParseHeader (sections, cursor, header, error);
    CHR (hr);

    fitsUnit = programStart <= end;
    CBRF (fitsUnit, error = "The line program's header runs past the end of its unit.");

    cursor.SetOffset (programStart);

    hr = program.RunProgram (cursor, end, header, error);
    CHR (hr);

    out = std::move (program);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseHeader
//
//  The fields after header_length, then the directory and file tables.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLineProgram::ParseHeader (
    const DwarfSections   & sections,
    ByteCursor            & cursor,
    Header                & header,
    std::string           & error)
{
    HRESULT  hr      = S_OK;
    bool     isCut   = false;



    header.minimumLength     = cursor.ReadU8();
    header.maximumOperations = cursor.ReadU8();
    header.defaultIsStmt     = cursor.ReadU8() != 0;
    header.lineBase          = (int8_t) cursor.ReadU8();
    header.lineRange         = cursor.ReadU8();
    header.opcodeBase        = cursor.ReadU8();

    CBRF (header.lineRange != 0,  error = "The line program's line_range is zero.");
    CBRF (header.opcodeBase != 0, error = "The line program's opcode_base is zero.");

    for (int i = 1; i < header.opcodeBase; i++)
    {
        header.opcodeLengths.push_back (cursor.ReadU8());
    }

    isCut = cursor.HasFailed();
    CBRF (!isCut, error = "The line program header is cut short.");

    hr = ParseEntries (sections, cursor, header.addressSize, false, error);
    CHR (hr);

    hr = ParseEntries (sections, cursor, header.addressSize, true, error);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseEntries
//
//  A directory or file table: an entry format of content type and form
//  pairs, then the entries. A file's path joins its directory and name. An
//  entry has at least one byte, so a count larger than the bytes left in the
//  unit fails.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLineProgram::ParseEntries (
    const DwarfSections   & sections,
    ByteCursor            & cursor,
    Byte                    addressSize,
    bool                    isFileTable,
    std::string           & error)
{
    HRESULT             hr          = S_OK;
    EntryFormat         format;
    DwarfAttributeSpec  spec;
    DwarfFormValue      value;
    DwarfLineFile       file;
    Md5::Digest         digest      = {};
    std::string         text;
    uint64_t            count       = 0;
    uint64_t            dirIndex    = 0;
    Byte                formatCount = cursor.ReadU8();
    bool                isCut       = false;
    bool                fitsUnit    = false;
    uint32_t            contentType = 0;
    uint32_t            contentForm = 0;



    for (Byte i = 0; i < formatCount; i++)
    {
        contentType = (uint32_t) cursor.ReadUleb128();
        contentForm = (uint32_t) cursor.ReadUleb128();
        format.emplace_back (contentType, contentForm);
    }

    count = cursor.ReadUleb128();
    isCut = cursor.HasFailed();
    CBRF (!isCut, error = "The line program's directory or file table is cut short.");

    fitsUnit = count <= cursor.GetRemaining();
    CBRF (fitsUnit, error = std::format ("The line program's directory or file table has a count of {}, which is more than its unit has room for.", count));

    for (uint64_t i = 0; i < count; i++)
    {
        file     = DwarfLineFile();
        dirIndex = 0;

        for (const auto & [type, form] : format)
        {
            spec      = DwarfAttributeSpec();
            spec.form = form;

            hr = DwarfAbbrev::ReadValue (cursor, spec, 0, addressSize, value, error);
            CHR (hr);

            if (type == DW_LNCT_path)
            {
                hr = sections.ResolveString (value, 0, text);
                CHRF (hr, error = "A line program path has a string that is not there.");
                file.name = text;
            }
            else if (type == DW_LNCT_directory_index)
            {
                dirIndex = value.unsignedValue;
            }
            else if (type == DW_LNCT_MD5 && value.block.size() == Md5::kDigestBytes)
            {
                std::copy (value.block.begin(), value.block.end(), digest.begin());
                file.md5 = Md5::ToHex (digest);
            }
        }

        if (!isFileTable)
        {
            m_directories.push_back (file.name);
            continue;
        }

        if (dirIndex < m_directories.size())
        {
            file.directory = m_directories[(size_t) dirIndex];
        }

        file.path = JoinPath (file.directory, file.name);
        m_files.push_back (std::move (file));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  JoinPath
//
////////////////////////////////////////////////////////////////////////////////

std::string DwarfLineProgram::JoinPath (const std::string & directory, const std::string & name)
{
    bool  isAbsolute = !name.empty() && (name[0] == '/' || name[0] == '\\' || (name.size() > 1 && name[1] == ':'));
    char  separator  = directory.find ('\\') != std::string::npos ? '\\' : '/';



    if (isAbsolute || directory.empty() || directory == ".")
    {
        return name;
    }

    if (directory.back() == '/' || directory.back() == '\\')
    {
        return directory + name;
    }

    return directory + separator + name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunProgram
//
//  The line number state machine over the opcodes up to the end of the unit.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLineProgram::RunProgram (
    ByteCursor            & cursor,
    size_t                  end,
    const Header          & header,
    std::string           & error)
{
    constexpr int  kMaxOpcode = 255;
    HRESULT        hr         = S_OK;
    State          state;
    Byte           opcode     = 0;
    int            adjusted   = 0;
    bool           isCut      = false;



    state.isStatement = header.defaultIsStmt;

    while (cursor.GetOffset() < end)
    {
        opcode = cursor.ReadU8();

        if (opcode >= header.opcodeBase)
        {
            adjusted       = opcode - header.opcodeBase;
            state.address += (uint32_t) (adjusted / header.lineRange) * header.minimumLength;
            state.line    += header.lineBase + adjusted % header.lineRange;
            AppendRow (state, false);
            continue;
        }

        switch (opcode)
        {
            case DW_LNS_extended_op:
                hr = RunExtended (cursor, header, state, error);
                CHR (hr);
                break;

            case DW_LNS_copy:               AppendRow (state, false); break;
            case DW_LNS_advance_pc:         state.address += (uint32_t) cursor.ReadUleb128() * header.minimumLength; break;
            case DW_LNS_advance_line:       state.line    += cursor.ReadSleb128(); break;
            case DW_LNS_set_file:           state.file     = (uint32_t) cursor.ReadUleb128(); break;
            case DW_LNS_set_column:         state.column   = (uint32_t) cursor.ReadUleb128(); break;
            case DW_LNS_negate_stmt:        state.isStatement = !state.isStatement; break;
            case DW_LNS_set_basic_block:    break;
            case DW_LNS_const_add_pc:       state.address += (uint32_t) ((kMaxOpcode - header.opcodeBase) / header.lineRange) * header.minimumLength; break;
            case DW_LNS_fixed_advance_pc:   state.address += cursor.ReadU16(); break;
            case DW_LNS_set_prologue_end:   break;
            case DW_LNS_set_epilogue_begin: break;

            default:
                //  A standard opcode past DW_LNS_set_isa: skip its ULEB operands.
                for (Byte i = 0; i < header.opcodeLengths[opcode - 1]; i++)
                {
                    cursor.ReadUleb128();
                }

                break;
        }

        isCut = cursor.HasFailed();
        CBRF (!isCut, error = "The line program runs past the end of its unit.");
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunExtended
//
//  An extended opcode: its length, then the opcode and operands. An unknown
//  one is skipped over by its length.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DwarfLineProgram::RunExtended (
    ByteCursor            & cursor,
    const Header          & header,
    State                 & state,
    std::string           & error)
{
    HRESULT   hr       = S_OK;
    uint64_t  length   = cursor.ReadUleb128();
    size_t    next     = 0;
    Byte      opcode   = 0;
    bool      isCut    = false;
    bool      fitsUnit = length <= cursor.GetRemaining();



    CBRF (length != 0, error = "The line program has an empty extended opcode.");
    CBRF (fitsUnit,    error = "A line program extended opcode runs past the end of its unit.");

    next   = cursor.GetOffset() + (size_t) length;

    opcode = cursor.ReadU8();

    switch (opcode)
    {
        case DW_LNE_end_sequence:
            AppendRow (state, true);
            state             = State();
            state.isStatement = header.defaultIsStmt;
            break;

        case DW_LNE_set_address:
            state.address = (uint32_t) cursor.ReadUnsigned ((size_t) length - 1);
            break;

        default:
            break;
    }

    cursor.SetOffset (next);
    isCut = cursor.HasFailed();
    CBRF (!isCut, error = "A line program extended opcode cannot be read.");

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendRow
//
////////////////////////////////////////////////////////////////////////////////

void DwarfLineProgram::AppendRow (const State & state, bool isEndSequence)
{
    DwarfLineRow  row;



    row.address       = state.address;
    row.file          = state.file;
    row.line          = (uint32_t) state.line;
    row.column        = state.column;
    row.isStatement   = state.isStatement;
    row.isEndSequence = isEndSequence;

    m_rows.push_back (row);
}
