#include "Pch.h"

#include "Cc65/Ld65Program.h"
#include "Cc65/Cc65ExprOp.h"
#include "Cc65/Cc65LibraryReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Program::GetSegment
//
////////////////////////////////////////////////////////////////////////////////

size_t Ld65Program::GetSegment (const std::string & name, Byte addressSize)
{
    auto         [entry, isNew] = m_segmentIndices.try_emplace (name, segments.size());
    Ld65Segment  segment;



    if (isNew)
    {
        segment.name        = name;
        segment.addressSize = addressSize;

        segments.push_back (std::move (segment));
    }

    return entry->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Program::FindSegment
//
////////////////////////////////////////////////////////////////////////////////

size_t Ld65Program::FindSegment (const std::string & name) const
{
    std::unordered_map<std::string, size_t>::const_iterator  found = m_segmentIndices.find (name);



    return found != m_segmentIndices.end() ? found->second : Ld65Segment::kNoSegment;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Program::AddLinkerConstant
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Program::AddLinkerConstant (const std::string & name, uint32_t value, const std::vector<uint32_t> & lines)
{
    Ld65Definition  definition;



    definition.value = (int32_t) value;
    definition.lines = lines;

    symbols.AddDefinition (name, std::move (definition));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Program::AddLinkerAddress
//
//  An address in a memory area.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Program::AddLinkerAddress (const std::string & name, size_t area, uint32_t offset, const std::vector<uint32_t> & lines)
{
    Ld65Definition  definition;
    Cc65ExprNode    literal;
    Cc65ExprNode    sum;



    literal.op    = Cc65Format::kExprLiteral;
    literal.value = (int32_t) offset;

    sum.op    = Cc65ExprOp::kAdd;
    sum.left  = AddLinkerNode (Cc65Format::kExprMemArea, area);
    sum.right = linkerObject.AddExpr (literal);

    definition.expr    = linkerObject.AddExpr (sum);
    definition.lines   = lines;
    definition.isLabel = true;

    symbols.AddDefinition (name, std::move (definition));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Program::AddLinkerNode
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Program::AddLinkerNode (Byte op, size_t number)
{
    Cc65ExprNode  node;



    node.op     = op;
    node.number = (uint32_t) number;

    return linkerObject.AddExpr (node);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Program::GetModuleTitle
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65Program::GetModuleTitle (size_t module) const
{
    const Ld65Module  & owner = modules[module];
    std::string         title = owner.object->title;



    if (owner.library != nullptr)
    {
        title = owner.library->path.substr (owner.library->path.find_last_of ("/\\") + 1) + "(" + title + ")";
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Program::DescribePlace
//
//  The linker's module has no title of interest: with no line, the place is
//  the command line.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65Program::DescribePlace (size_t module, const std::vector<uint32_t> & lines) const
{
    constexpr size_t          kMaxLines = 5;
    const Cc65Object        & object    = *modules[module].object;
    std::vector<std::string>  places;
    std::string               text;



    for (uint32_t index : lines)
    {
        const Cc65LineInfo  & line  = object.lineInfos[index];
        std::string           file  = line.file < object.files.size() ? object.GetString (object.files[line.file].name) : object.title;

        std::string           place = std::format ("{}({})", file, line.line);

        //  A line can use a symbol several times.
        if (std::ranges::find (places, place) == places.end())
        {
            places.push_back (place);
        }
    }

    for (size_t index = 0; index < std::min (places.size(), kMaxLines); index++)
    {
        text += (index > 0 ? ", " : "") + places[index];
    }

    if (places.size() > kMaxLines)
    {
        text += ", ...";
    }

    if (module != kLinkerModule)
    {
        text = GetModuleTitle (module) + (text.empty() ? "" : ": ") + text;
    }
    else if (text.empty())
    {
        text = "the command line";
    }

    return text;
}
