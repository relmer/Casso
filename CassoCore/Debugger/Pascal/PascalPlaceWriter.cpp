#include "Pch.h"

#include "Debugger/Pascal/PascalPlaceWriter.h"

#include "Debugger/Pascal/PascalLibrary.h"
#include "Debugger/Pascal/PascalRoutine.h"
#include "Debugger/Pascal/PascalValueText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::Quote
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalPlaceWriter::Quote (std::string_view text)
{
    std::string  quoted = "'";



    for (char c : text)
    {
        quoted += c;

        if (c == '\'')
        {
            quoted += c;
        }
    }

    return quoted + "'";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::Enclose
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalPlaceWriter::Enclose (const Text & text, Level level)
{
    return (text.level >= level) ? text.text : "(" + text.text + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetOperator
//
////////////////////////////////////////////////////////////////////////////////

const char * PascalPlaceWriter::GetOperator (PascalOperator op)
{
    switch (op)
    {
        case PascalOperator::Add:          return "+";
        case PascalOperator::Subtract:     return "-";
        case PascalOperator::Negate:       return "-";
        case PascalOperator::Multiply:     return "*";
        case PascalOperator::Divide:       return "/";
        case PascalOperator::Div:          return "DIV";
        case PascalOperator::Mod:          return "MOD";
        case PascalOperator::And:          return "AND";
        case PascalOperator::Or:           return "OR";
        case PascalOperator::Not:          return "NOT";
        case PascalOperator::Equal:        return "=";
        case PascalOperator::NotEqual:     return "<>";
        case PascalOperator::Less:         return "<";
        case PascalOperator::LessEqual:    return "<=";
        case PascalOperator::Greater:      return ">";
        case PascalOperator::GreaterEqual: return ">=";
        case PascalOperator::In:           return "IN";
        default:                           return "";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetLevel
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Level PascalPlaceWriter::GetLevel (PascalOperator op)
{
    switch (op)
    {
        case PascalOperator::Add:
        case PascalOperator::Subtract:
        case PascalOperator::Negate:
        case PascalOperator::Or:
            return Level::Sum;

        case PascalOperator::Multiply:
        case PascalOperator::Divide:
        case PascalOperator::Div:
        case PascalOperator::Mod:
        case PascalOperator::And:
            return Level::Term;

        case PascalOperator::Not:
            return Level::Factor;

        default:
            return Level::Relation;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetScalar
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Scalar PascalPlaceWriter::GetScalar (int type) const
{
    switch (Get (m_declarations.types.GetHost (type)).kind)
    {
        case PascalType::Kind::Char:        return Scalar::Char;
        case PascalType::Kind::Boolean:     return Scalar::Boolean;
        case PascalType::Kind::Pointer:     return Scalar::Pointer;
        case PascalType::Kind::Enumeration: return Scalar::Enumeration;
        default:                            return Scalar::Integer;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetClassType
//
////////////////////////////////////////////////////////////////////////////////

int PascalPlaceWriter::GetClassType (Class value) const
{
    switch (value)
    {
        case Class::Boolean: return PascalTypes::kBoolean;
        case Class::Char:    return PascalTypes::kChar;
        case Class::Real:    return PascalTypes::kReal;
        default:             return PascalTypes::kInteger;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::IsFit
//
////////////////////////////////////////////////////////////////////////////////

bool PascalPlaceWriter::IsFit (int type, const Want & want) const
{
    const PascalType  & of      = Get (type);
    bool                isArray = of.kind == PascalType::Kind::Array;



    switch (want.kind)
    {
        case Want::Kind::Word:        return of.size == 1 && (m_declarations.types.IsOrdinal (type) || of.kind == PascalType::Kind::Pointer);
        case Want::Kind::Pointer:     return of.kind == PascalType::Kind::Pointer;
        case Want::Kind::Real:        return of.kind == PascalType::Kind::Real;
        case Want::Kind::LongInteger: return of.kind == PascalType::Kind::LongInteger && (want.words == 0 || of.size == want.words);
        case Want::Kind::Set:         return of.kind == PascalType::Kind::Set && (want.words == 0 || of.size == want.words);
        case Want::Kind::String:      return of.kind == PascalType::Kind::String;
        case Want::Kind::Bytes:       return isArray && of.perWord == PascalTypes::kCharsPerWord;
        case Want::Kind::Packed:      return isArray && of.perWord == want.words;
        case Want::Kind::Array:       return isArray && of.perWord == 0 && Get (of.base).size == want.words;
        case Want::Kind::File:        return of.kind == PascalType::Kind::File;
        case Want::Kind::Size:        return of.size == want.words;
        case Want::Kind::Type:        return type == want.type;
        case Want::Kind::Any:         return true;
        default:                      return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::Search
//
//  The parts of a place that are at its offset and are what the code uses there, the
//  largest first. The record of a WITH has no text, so only its fields can be used.
//  With hasElements an array's elements are searched too. The compiler's code for an
//  element has an index, so one is found here only in an array the user entered.
//
////////////////////////////////////////////////////////////////////////////////

void PascalPlaceWriter::Search (const Place & from, const Want & want, int depth, std::vector<Place> & outFound, bool hasElements) const
{
    const PascalType  & type = Get (from.type);



    if (depth > kMaxDepth || (int) outFound.size() > kMaxFound)
    {
        return;
    }

    if (from.offset == 0 && !from.text.empty() && IsFit (from.type, want))
    {
        outFound.push_back (from);
    }

    if (hasElements && type.kind == PascalType::Kind::Array && type.perWord == 0 && !from.text.empty())
    {
        int    size  = (std::max) (1, Get (type.base).size);
        Place  inner;

        inner.text      = JoinIndex (from, m_declarations.types.GetOrdinalText (type.index, type.first + from.offset / size));
        inner.type      = type.base;
        inner.offset    = from.offset % size;
        inner.isIndexed = true;
        Search (inner, want, depth + 1, outFound, hasElements);
    }

    if (type.kind != PascalType::Kind::Record)
    {
        return;
    }

    for (const PascalField & field : type.fields)
    {
        const PascalPart  & part = field.part;
        Place               inner;

        inner.text   = from.text.empty() ? field.identifier : from.text + "." + field.identifier;
        inner.type   = part.type;
        inner.offset = from.offset - part.offset;

        if (part.bitWidth > 0)
        {
            if (inner.offset == 0 && want.kind == Want::Kind::Bits && part.bitOffset == want.bit && part.bitWidth == want.width)
            {
                outFound.push_back (inner);
            }

            continue;
        }

        if (inner.offset >= 0 && inner.offset < (std::max) (1, Get (part.type).size))
        {
            Search (inner, want, depth + 1, outFound, hasElements);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::Resolve
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::Resolve (const Place & from, const Want & want, int preferred)
{
    std::vector<Place>  found;
    auto                best = found.end();



    Search (from, want, 0, found);

    if (found.empty())
    {
        m_isInexact = true;
        Search (from, want, 0, found, true);
    }

    if (found.empty())
    {
        return { from.text.empty() ? std::string (Get (from.type).fields.empty() ? "" : Get (from.type).fields[0].identifier) : from.text, from.type, 0, from.isIndexed };
    }

    best = std::ranges::find (found, preferred, &Place::type);

    if (best == found.end() && preferred != kAnyType && want.kind == Want::Kind::Word)
    {
        best = std::ranges::find_if (found, [&] (const Place & place) { return GetScalar (place.type) == GetScalar (preferred); });
    }

    return (best != found.end()) ? *best : found.front();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::FindVariable
//
////////////////////////////////////////////////////////////////////////////////

const PascalVariable * PascalPlaceWriter::FindVariable (const PascalCell & cell) const
{
    auto                    other = m_others.find (cell.scope);
    int                     scope = (cell.scope >= 0) ? cell.scope : (other != m_others.end()) ? other->second : -1;
    const PascalVariable  * best  = nullptr;



    if (scope < 0 || scope >= (int) m_declarations.scopes.size())
    {
        return nullptr;
    }

    for (const PascalVariable & variable : m_declarations.scopes[(size_t) scope].variables)
    {
        int  size = variable.isByReference ? 1 : (std::max) (1, Get (variable.type).size);

        if (variable.source != 0 && variable.source == cell.offset)
        {
            return &variable;
        }

        if (cell.offset >= variable.offset && cell.offset < variable.offset + size)
        {
            best = &variable;
        }
    }

    return best;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetVariable
//
//  A word no declaration has is one of a procedure that isn't decompiled.
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::GetVariable (const PascalCell & cell)
{
    const PascalVariable  * variable = FindVariable (cell);



    if (variable == nullptr)
    {
        m_isInexact = true;
        return { std::format ("W{}", cell.offset), PascalTypes::kInteger, 0 };
    }

    return { variable->identifier, variable->type, variable->isByReference ? 0 : cell.offset - variable->offset };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetPointer
//
//  The pointer at a place that can have an integer in the same word.
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::GetPointer (const Place & from, int preferred)
{
    std::vector<Place>  found;



    Search (from, { Want::Kind::Pointer }, 0, found);

    return Resolve (from, { found.empty() ? Want::Kind::Word : Want::Kind::Pointer }, preferred);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetTarget
//
//  What an address is of: a file's component, the caller's variable of a VAR
//  parameter, the record of a WITH, or what a pointer is to.
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::GetTarget (const Expression & address)
{
    bool                    isVariable = address.kind == Kind::Load && address.words == 1 && address.a->kind == Kind::Variable;
    auto                    with       = isVariable ? m_withs.find (address.a->cell) : m_withs.end();
    const PascalVariable  * variable   = isVariable ? FindVariable (address.a->cell) : nullptr;
    Place                   place;
    int                     type       = 0;



    if (with != m_withs.end())
    {
        return { std::string(), with->second, 0 };
    }

    if (variable != nullptr && (variable->isByReference || (variable->source != 0 && variable->source == address.a->cell.offset)))
    {
        return { variable->identifier, variable->type, 0 };
    }

    if (address.kind == Kind::Load)
    {
        std::vector<Place>  files;

        Search (GetPlace (*address.a), { Want::Kind::File }, 0, files);

        if (!files.empty())
        {
            place      = files.front();
            type       = Get (place.type).base;
            place.text = place.text + "^";
            place.type = (place.type == PascalTypes::kText || place.type == PascalTypes::kInteractive) ? PascalTypes::kChar : type;
            return place;
        }
    }

    if (address.kind == Kind::Address)
    {
        return GetPlace (*address.a);
    }

    if (address.kind == Kind::Load && address.words == 1)
    {
        place = GetPointer (GetPlace (*address.a));

        if (Get (place.type).kind == PascalType::Kind::Pointer)
        {
            return { place.text + "^", Get (place.type).base, 0 };
        }
    }

    type        = GetType (address);
    m_isInexact = m_isInexact || Get (type).kind != PascalType::Kind::Pointer;

    return { Enclose (GetNatural (address), Level::Factor) + "^", (Get (type).kind == PascalType::Kind::Pointer) ? Get (type).base : PascalTypes::kInteger, 0 };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::JoinIndex
//
//  An index after another one is in the same brackets.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalPlaceWriter::JoinIndex (const Place & array, const std::string & index)
{
    return array.isIndexed ? array.text.substr (0, array.text.size() - 1) + ", " + index + "]" : array.text + "[" + index + "]";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::AddIndex
//
//  Puts an index after an array.
//
////////////////////////////////////////////////////////////////////////////////

void PascalPlaceWriter::AddIndex (Place & ioPlace, const Expression & element)
{
    const PascalType  & array   = Get (ioPlace.type);
    const Expression  * index   = element.b;
    int                 least   = (array.kind == PascalType::Kind::Array) ? array.first : 0;
    int                 type    = (array.kind == PascalType::Kind::Array) ? array.index : PascalTypes::kInteger;
    bool                isBased = !element.isChecked && least != 0 && index->kind == Kind::Binary && index->op == PascalOperator::Subtract && (index->b->IsNumber (least) || (index->b->kind == Kind::Unary && index->b->a->IsNumber (-least)));
    std::string         text;



    m_range.has   = m_range.has || element.isChecked;
    m_range.lacks = m_range.lacks || !element.isChecked;

    if (type == PascalTypes::kBoolean && index->IsOrdinalBoolean())
    {
        text = GetWord (*index->a, type).text;
    }
    else if (isBased)
    {
        text = GetWord (*index->a, type).text;
    }
    else if (element.isChecked || least == 0)
    {
        text        = GetWord (*index, type).text;
        m_isInexact = m_isInexact || (element.isChecked && array.kind == PascalType::Kind::Array && (element.low != array.first || element.high != array.last));
    }
    else
    {
        text        = Enclose (GetWord (*index, PascalTypes::kInteger), Level::Sum) + std::format (" {} {}", (least < 0) ? '-' : '+', std::abs (least));
        m_isInexact = true;
    }

    ioPlace.text      = JoinIndex (ioPlace, text);
    ioPlace.isIndexed = true;
    ioPlace.offset    = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetElement
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::GetElement (const Expression & element)
{
    bool                isPacked = element.kind == Kind::PackedElement;
    std::vector<Place>  found;
    Place               from     = GetPlace (*element.a);
    Want                want     = { isPacked ? Want::Kind::Packed : Want::Kind::Array, isPacked ? element.number : element.words };
    Place               place;



    Search (from, want, 0, found);

    auto  same = std::ranges::find_if (found, [&] (const Place & one) { return element.isChecked && Get (one.type).first == element.low && Get (one.type).last == element.high; });

    place = (same != found.end()) ? *same : Resolve (from, want);

    AddIndex (place, element);
    place.type = (Get (place.type).kind == PascalType::Kind::Array) ? Get (place.type).base : PascalTypes::kInteger;

    return place;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetByte
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::GetByte (const Expression & byte)
{
    std::vector<Place>  found;
    Place               from  = GetPlace (*byte.a);
    Place               place;



    if (byte.value != Class::String)
    {
        Search (from, { Want::Kind::Bytes }, 0, found);
    }

    place = found.empty() ? Resolve (from, { Want::Kind::String }) : found.front();

    AddIndex (place, byte);
    place.type = (Get (place.type).kind == PascalType::Kind::Array) ? Get (place.type).base : PascalTypes::kChar;

    return place;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetPlace
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::GetPlace (const Expression & place)
{
    Place  found;



    switch (place.kind)
    {
        case Kind::Variable:
            return GetVariable (place.cell);

        case Kind::Target:
            return GetTarget (*place.a);

        case Kind::Part:
            found         = GetPlace (*place.a);
            found.offset += place.low;
            return found;

        case Kind::Element:
        case Kind::PackedElement:
            return GetElement (place);

        case Kind::Byte:
            return GetByte (place);

        case Kind::Bits:
            return Resolve (GetPlace (*place.a), { Want::Kind::Bits, 0, place.high, place.low });

        case Kind::Chars:
            return { Quote (place.text), PascalTypes::kString, 0 };

        default:
            m_isInexact = true;
            return { GetNatural (place).text, PascalTypes::kInteger, 0 };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetPlace
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::GetPlace (const Expression & place, const Want & want, int preferred)
{
    Place  found   = GetPlace (place);
    bool   isWhole = place.kind == Kind::Bits || place.kind == Kind::PackedElement || place.kind == Kind::Byte;



    return isWhole ? found : Resolve (found, want, preferred);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetAddressed
//
//  The variable whose address is an argument.
//
////////////////////////////////////////////////////////////////////////////////

PascalPlaceWriter::Place PascalPlaceWriter::GetAddressed (const Expression & address)
{
    if (address.IsPlace())
    {
        return GetPlace (address);
    }

    return (address.kind == Kind::Address || (address.kind == Kind::Load && address.words != 1)) ? GetPlace (*address.a) : GetTarget (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPlaceWriter::GetFile
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalPlaceWriter::GetFile (const Expression & file)
{
    return GetPlace (file, { Want::Kind::File }).text;
}
