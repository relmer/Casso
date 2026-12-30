#include "Pch.h"

#include "Debugger/Pascal/PascalWatchRows.h"
#include "Debugger/Pascal/PascalExpressionEvaluator.h"
#include "Debugger/Pascal/PascalExpressionParser.h"
#include "Debugger/Pascal/PascalValueText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::GetFrameRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> PascalWatchRows::GetFrameRows() const
{
    return GetScopeRows (m_context.GetScope());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::GetScopeRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> PascalWatchRows::GetScopeRows (int scope) const
{
    std::vector<CWatchRow>  rows;



    if (scope < 0)
    {
        return rows;
    }

    for (const PascalVariable & variable : m_context.GetDeclarations()->scopes[(size_t) scope].variables)
    {
        PascalPlace             place;
        std::string             error;
        std::vector<CWatchRow>  own;



        if (m_context.TryGetPlace ({ &m_context.GetDeclarations()->scopes[(size_t) scope], &variable }, place, error))
        {
            AddRows (variable.identifier, variable.identifier, place, 0, own);
        }
        else
        {
            own.push_back (MakeErrorRow (variable.identifier, error));
        }

        rows.insert (rows.end(), std::make_move_iterator (own.begin()), std::make_move_iterator (own.end()));
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::GetVariableRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> PascalWatchRows::GetVariableRows (const std::string & identifier) const
{
    std::vector<CWatchRow>  rows;
    PascalPlace             place;
    std::string             error;



    if (!m_context.TryFindVariable (identifier, place, error))
    {
        return { MakeErrorRow (identifier, error) };
    }

    AddRows (identifier, identifier, place, 0, rows);
    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::GetExpressionRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> PascalWatchRows::GetExpressionRows (const std::string & text) const
{
    PascalExpressionEvaluator  evaluator (m_context);
    PascalSyntax               syntax;
    PascalPlace                place;
    PascalValue                value;
    std::string                error;
    std::string                other;
    CWatchRow                  row;
    std::vector<CWatchRow>     rows;



    if (!PascalExpressionParser::TryParse (text, syntax, error))
    {
        return { MakeErrorRow (text, error) };
    }

    if (evaluator.TryFindPlace (syntax, place, other))
    {
        AddRows (text, text, place, 0, rows);
        return rows;
    }

    if (!evaluator.TryEvaluate (syntax, value, error))
    {
        return { MakeErrorRow (text, error) };
    }

    row.path     = text;
    row.name     = text;
    row.typeName = value.GetTypeText (m_context.GetDeclarations()->types);
    row.value    = value.GetText     (m_context.GetDeclarations()->types);
    return { row };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::MakeErrorRow
//
////////////////////////////////////////////////////////////////////////////////

CWatchRow PascalWatchRows::MakeErrorRow (const std::string & text, const std::string & error, int depth)
{
    CWatchRow  row;



    row.path    = text;
    row.name    = text;
    row.value   = error;
    row.isError = true;
    row.depth   = depth;
    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::IsExpandable
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchRows::IsExpandable (const PascalType & type)
{
    switch (type.kind)
    {
        case PascalType::Kind::Set:
        case PascalType::Kind::Array:
        case PascalType::Kind::Record:
        case PascalType::Kind::Pointer:
        case PascalType::Kind::File:
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::MakeRow
//
////////////////////////////////////////////////////////////////////////////////

CWatchRow PascalWatchRows::MakeRow (const std::string & path, const std::string & name, const PascalPlace & place, int depth) const
{
    const PascalTypes  & types = m_context.GetDeclarations()->types;
    std::vector<Word>    words;
    CWatchRow            row;



    if (!m_context.TryRead (place, words))
    {
        row      = MakeErrorRow (path, "Memory here can't be read.", depth);
        row.name = name;
        return row;
    }

    row.path         = path;
    row.name         = name;
    row.typeName     = types.GetText (place.type);
    row.depth        = depth;
    row.isExpandable = IsExpandable (types.Get (place.type)) && depth < kMaxDepth;
    row.space        = m_context.GetSpace();
    row.declarations       = m_context.GetDeclarations();
    row.type         = place.type;
    row.bitOffset    = (uint32_t) place.bitOffset;
    row.bitSize      = (uint32_t) place.bitWidth;

    for (size_t i = 0; i < words.size() * kWordBytes; i++)
    {
        row.storage.push_back (PascalValueText::GetByte (words, i));

        if (!place.isShared)
        {
            row.targets.push_back ({ .address = (Word) (place.address + i) });
        }
    }

    if (place.bitWidth > 0)
    {
        words[0] = (Word) ((words[0] >> place.bitOffset) & ((1 << place.bitWidth) - 1));
    }

    row.value = PascalValueText::Format (types, place.type, words);
    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::AddRows
//
////////////////////////////////////////////////////////////////////////////////

void PascalWatchRows::AddRows (const std::string & path, const std::string & name, const PascalPlace & place, int depth, Rows & ioRows) const
{
    const PascalType  & type = m_context.GetDeclarations()->types.Get (place.type);



    if (ioRows.size() >= kMaxRows)
    {
        return;
    }

    ioRows.push_back (MakeRow (path, name, place, depth));

    if (!ioRows.back().isExpandable)
    {
        return;
    }

    switch (type.kind)
    {
        case PascalType::Kind::Array:    AddElements  (path, place, depth + 1, ioRows); break;
        case PascalType::Kind::Set:      AddMembers   (path, place, depth + 1, ioRows); break;
        case PascalType::Kind::Pointer:  AddTarget    (path, place, depth + 1, ioRows); break;
        case PascalType::Kind::File:     AddFileState (path, place, depth + 1, ioRows); break;

        default:
            for (const PascalField & field : type.fields)
            {
                AddRows (path + "." + field.identifier, field.identifier, place.GetPart (field.part), depth + 1, ioRows);
            }

            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::AddElements
//
////////////////////////////////////////////////////////////////////////////////

void PascalWatchRows::AddElements (const std::string & path, const PascalPlace & place, int depth, Rows & ioRows) const
{
    const PascalTypes  & types = m_context.GetDeclarations()->types;
    const PascalType   & array = types.Get (place.type);
    int                  end   = (std::min) (array.last, array.first + kMaxElements - 1);
    std::string          rest;



    for (int i = array.first; i <= end; i++)
    {
        std::string  index = "[" + types.GetOrdinalText (array.index, i) + "]";



        AddRows (path + index, index, place.GetPart (types.GetElement (place.type, i)), depth, ioRows);
    }

    if (end < array.last)
    {
        rest = types.GetOrdinalText (array.index, end + 1);
        ioRows.push_back (MakeErrorRow (std::format ("{}[{}..{}]", path, rest, types.GetOrdinalText (array.index, array.last)),
                                        std::format ("{} more elements. Watch one by its index, as {}[{}].", array.last - end, path, rest), depth));
        ioRows.back().name    = std::format ("[{}..{}]", rest, types.GetOrdinalText (array.index, array.last));
        ioRows.back().isError = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::AddMembers
//
//  Every value the set can have, as a Boolean, or only its members for a set of
//  more than can be listed.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWatchRows::AddMembers (const std::string & path, const PascalPlace & place, int depth, Rows & ioRows) const
{
    const PascalTypes  & types   = m_context.GetDeclarations()->types;
    const PascalType   & base    = types.Get (types.Get (place.type).base);
    bool                 isWhole = base.last - base.first < kMaxElements;
    std::vector<Word>    words;
    int                  listed  = 0;



    m_context.TryRead (place, words);
    words[0] = (Word) (words[0] >> place.bitOffset);

    for (int i = base.first; i <= base.last && listed < kMaxElements; i++)
    {
        bool         isMember = ((words[(size_t) i / PascalTypes::kWordBits] >> (i % PascalTypes::kWordBits)) & 1) != 0;
        std::string  member   = types.GetOrdinalText (types.Get (place.type).base, i);
        PascalPart   bit      = { PascalTypes::kBoolean, i / PascalTypes::kWordBits, place.bitOffset + i % PascalTypes::kWordBits, 1 };



        if (isWhole || isMember)
        {
            AddRows (member + " IN " + path, member, place.GetPart (bit), depth, ioRows);
            listed++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::AddTarget
//
//  The fields of a record a pointer is to are under the pointer itself.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWatchRows::AddTarget (const std::string & path, const PascalPlace & place, int depth, Rows & ioRows) const
{
    PascalPlace  target;
    std::string  error;
    std::string  name   = path + "^";



    if (!m_context.TryDeref (place, target, error))
    {
        ioRows.push_back (MakeErrorRow (name, error, depth));
        return;
    }

    const PascalType  & type = m_context.GetDeclarations()->types.Get (target.type);

    if (type.kind != PascalType::Kind::Record)
    {
        AddRows (name, name, target, depth, ioRows);
        return;
    }

    for (const PascalField & field : type.fields)
    {
        AddRows (name + "." + field.identifier, field.identifier, target.GetPart (field.part), depth, ioRows);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::AddFileState
//
////////////////////////////////////////////////////////////////////////////////

void PascalWatchRows::AddFileState (const std::string & path, const PascalPlace & place, int depth, Rows & ioRows) const
{
    int          element = m_context.GetDeclarations()->types.Get (place.type).base;
    PascalPart   eof     = { PascalTypes::kBoolean, PascalValueText::kFileEof,  0, 0 };
    PascalPart   eoln    = { PascalTypes::kBoolean, PascalValueText::kFileEoln, 0, 0 };
    PascalPart   buffer  = { element, PascalTypes::kFileBufferStart, 0, 0 };
    std::string  name    = "EOF(" + path + ")";



    AddRows (name, name, place.GetPart (eof), depth, ioRows);

    if (element == PascalTypes::kChar)
    {
        name = "EOLN(" + path + ")";
        AddRows (name, name, place.GetPart (eoln), depth, ioRows);
    }

    if (element >= 0)
    {
        name = path + "^";
        AddRows (name, name, place.GetPart (buffer), depth, ioRows);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::IsValueEditable
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchRows::IsValueEditable (const CWatchRow & row)
{
    return row.declarations != nullptr && !row.isError && PascalValueText::IsEditable (row.declarations->types, row.type);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows::TryMakeEdit
//
//  Only the bytes that change are written, or the first byte for a value that is
//  there already.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchRows::TryMakeEdit (
    const CWatchRow                               & row,
    const std::string                             & text,
    std::vector<std::pair<CByteTarget, Byte>>     & outWrites,
    std::string                                   & outError)
{
    std::vector<Word>  words (row.storage.size() / kWordBytes, 0);
    std::vector<Word>  value;
    Word               mask = 0;



    outWrites.clear();

    if (row.declarations == nullptr || row.targets.size() != row.storage.size() || words.empty())
    {
        outError = (row.declarations != nullptr) ? "The procedure hasn't copied this parameter yet, so it can't be changed here." : "This value can't be changed.";
        return false;
    }

    for (size_t i = 0; i < row.storage.size(); i++)
    {
        PascalValueText::SetByte (words, i, row.storage[i]);
    }

    value = words;

    if (!PascalValueText::TryParse (row.declarations->types, row.type, text, value, outError))
    {
        return false;
    }

    if (row.bitSize > 0)
    {
        mask     = (Word) (((1 << row.bitSize) - 1) << row.bitOffset);
        value[0] = (Word) ((words[0] & ~mask) | ((value[0] << row.bitOffset) & mask));
    }

    for (size_t i = 0; i < row.storage.size(); i++)
    {
        Byte  byte = PascalValueText::GetByte (value, i);



        if (byte != row.storage[i])
        {
            outWrites.emplace_back (row.targets[i], byte);
        }
    }

    if (outWrites.empty())
    {
        outWrites.emplace_back (row.targets[0], row.storage[0]);
    }

    return true;
}
