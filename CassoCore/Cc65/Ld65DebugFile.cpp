#include "Pch.h"

#include "Cc65/Ld65DebugFile.h"
#include "Cc65/Ld65Evaluator.h"
#include "Cc65/Ld65LinkInput.h"
#include "Cc65/Ld65Program.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::Ld65DebugFile
//
////////////////////////////////////////////////////////////////////////////////

Ld65DebugFile::Ld65DebugFile (Ld65Program & program, const Ld65LinkInput & input, Ld65Evaluator & evaluator) :
    m_program   (program),
    m_input     (input),
    m_evaluator (evaluator)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::Build
//
////////////////////////////////////////////////////////////////////////////////

DebugFile Ld65DebugFile::Build()
{
    constexpr int  kMajorVersion = 2;



    m_file       = {};
    m_file.major = kMajorVersion;

    AddModules();
    AddFiles();
    AddLibraries();
    AddSegments();

    for (const Module & module : m_modules)
    {
        AddCSymbols (module);
        AddSpans    (module);
        AddLines    (module);
        AddScopes   (module);
        AddSymbols  (module);
    }

    return std::move (m_file);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddModules
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddModules()
{
    Module  next;



    for (size_t index : m_program.linkOrder)
    {
        const Cc65Object & object = *m_program.modules[index].object;
        size_t             i      = 0;
        Module             module = next;

        module.index  = index;
        module.object = &object;

        for (i = 0; i < object.debugSymbols.size(); i++)
        {
            if ((object.debugSymbols[i].flags & Cc65Format::kSymbolIsExport) != 0)
            {
                module.exports[object.GetString (object.debugSymbols[i].name)] = module.symbols + (int) i;
            }
        }

        next.lines   += (int) object.lineInfos.size();
        next.spans   += (int) object.spans.size();
        next.scopes  += (int) object.scopes.size();
        next.symbols += (int) object.debugSymbols.size();

        m_positions[index] = m_modules.size();
        m_modules.push_back (std::move (module));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddFiles
//
//  A file that several modules include has one record. The records are in the
//  order in which the linker first reads each name.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddFiles()
{
    using Key = std::tuple<std::string, uint32_t, uint32_t>;

    std::vector<const Cc65Object *>                 objects = GetReadOrder();
    std::unordered_map<std::string, size_t>         order   = GetTextOrder (objects);
    std::unordered_map<const Cc65Object *, size_t>  linked;
    std::map<Key, size_t>                           indices;
    std::vector<DebugSourceFile>                    files;
    std::vector<size_t>                             sorted;
    size_t                                          i       = 0;



    for (i = 0; i < m_modules.size(); i++)
    {
        linked[m_modules[i].object] = i;
    }

    for (const Cc65Object * object : objects)
    {
        auto  module = linked.find (object);

        for (const Cc65SourceFile & source : object->files)
        {
            const std::string  & name           = object->GetString (source.name);
            auto                 [entry, isNew] = indices.try_emplace ({ name, source.modified, source.size }, files.size());

            if (isNew)
            {
                files.push_back ({ 0, name, source.size, source.modified });
            }

            if (module != linked.end())
            {
                files[entry->second].modules.push_back ((int) module->second);
                m_modules[module->second].files.push_back ((int) entry->second);
            }
        }
    }

    for (i = 0; i < files.size(); i++)
    {
        if (!files[i].modules.empty())
        {
            sorted.push_back (i);
        }
    }

    std::ranges::stable_sort (sorted, {}, [&] (size_t index) { return order[files[index].name]; });

    for (size_t index : sorted)
    {
        files[index].id = (int) m_file.files.size();
        m_file.files.push_back (files[index]);
    }

    for (Module & module : m_modules)
    {
        for (int & file : module.files)
        {
            file = files[(size_t) file].id;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddLibraries
//
//  The libraries that have a linked module, and the module records.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddLibraries()
{
    std::unordered_map<const Cc65Library *, int>  ids;



    for (const Cc65Library & library : m_input.libraries)
    {
        bool  isUsed = std::ranges::any_of (m_modules, [&] (const Module & module) { return m_program.modules[module.index].library == &library; });

        if (isUsed)
        {
            ids[&library] = (int) m_file.libraries.size();
            m_file.libraries.push_back ({ ids[&library], library.path });
        }
    }

    for (const Module & module : m_modules)
    {
        auto  library = ids.find (m_program.modules[module.index].library);

        m_file.modules.push_back ({ (int) m_file.modules.size(), module.object->title, module.files.empty() ? 0 : module.files.front(),
                                    library == ids.end() ? -1 : library->second });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddSegments
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddSegments()
{
    for (const Ld65Segment & segment : m_program.segments)
    {
        int32_t       bank = segment.area == Ld65Segment::kNoArea ? Cc65ExprNode::kNone : m_program.areas[segment.area].source->bank;
        DebugSegment  each = { (int) m_file.segments.size(), segment.name, segment.address, segment.size };

        each.addressSize  = DescribeAddressSize (segment.addressSize);
        each.isReadOnly   = segment.isReadOnly;
        each.outputFile   = segment.outputFile;
        each.outputOffset = segment.outputOffset;

        if (bank != Cc65ExprNode::kNone && m_evaluator.IsConst (Ld65Program::kLinkerModule, bank))
        {
            each.bank = m_evaluator.Evaluate (Ld65Program::kLinkerModule, bank);
        }

        m_file.segments.push_back (std::move (each));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddLines
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddLines (const Module & module)
{
    constexpr uint32_t  kTypeMask = (1 << Cc65Format::kLineDepthShift) - 1;



    for (const Cc65LineInfo & line : module.object->lineInfos)
    {
        m_file.lines.push_back ({ (int) m_file.lines.size(), module.files[line.file], (int) line.line, (DebugLineType) (line.type & kTypeMask),
                                  (int) (line.type >> Cc65Format::kLineDepthShift), AddSpanBase (line.spans, module.spans) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddSpans
//
//  A span is relative to its segment, and in the object it is relative to the
//  module's part of the segment.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddSpans (const Module & module)
{
    for (const Cc65Span & span : module.object->spans)
    {
        const Ld65Section  & section = m_program.modules[module.index].sections[span.section];
        DebugSpan            each    = { (int) m_file.spans.size(), (int) section.segment, section.offset + span.offset, span.size };

        each.type = span.type == 0 ? -1 : GetType (*module.object, span.type);

        m_file.spans.push_back (std::move (each));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddScopes
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddScopes (const Module & module)
{
    int  index = 0;



    for (const Cc65Scope & scope : module.object->scopes)
    {
        DebugScope  each = { module.scopes + index, module.object->GetString (scope.name), (int) m_positions[module.index] };

        each.parent = (int) scope.parent == index ? -1 : module.scopes + (int) scope.parent;
        each.type   = DescribeScope (scope.type);
        each.size   = (scope.flags & Cc65Format::kScopeHasSize)  != 0 ? scope.size : 0;
        each.label  = (scope.flags & Cc65Format::kScopeHasLabel) != 0 ? module.symbols + (int) scope.label : -1;
        each.spans  = AddSpanBase (scope.spans, module.spans);

        m_file.scopes.push_back (std::move (each));
        index++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddSymbols
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddSymbols (const Module & module)
{
    for (const Cc65Symbol & symbol : module.object->debugSymbols)
    {
        bool         isExpr  = (symbol.flags & Cc65Format::kSymbolIsExpr) != 0;
        bool         isLocal = (symbol.flags & Cc65Format::kSymbolCheapLocal) != 0;
        size_t       segment = Ld65Segment::kNoSegment;
        DebugSymbol  each;

        each.id              = (int) m_file.symbols.size();
        each.name            = module.object->GetString (symbol.name);
        each.addressSize     = DescribeAddressSize (symbol.addressSize);
        each.size            = (symbol.flags & Cc65Format::kSymbolHasSize) != 0 ? symbol.size : 0;
        each.scope           = isLocal ? -1 : module.scopes + (int) symbol.owner;
        each.parent          = isLocal ? module.symbols + (int) symbol.owner : -1;
        each.definitionLines = AddBase (symbol.definitionLines, module.lines);
        each.referenceLines  = AddBase (symbol.referenceLines,  module.lines);

        if ((symbol.flags & Cc65Format::kSymbolIsImport) != 0)
        {
            each.type     = "imp";
            each.exported = FindExport (module.object->GetString (module.object->imports[symbol.importId].name));
        }
        else
        {
            each.type    = (symbol.flags & Cc65Format::kSymbolIsLabel) != 0 ? "lab" : "equ";
            each.value   = isExpr ? (uint32_t) m_evaluator.Evaluate (module.index, symbol.expr) : symbol.value;
            segment      = isExpr ? m_evaluator.GetSegment (module.index, symbol.expr) : Ld65Segment::kNoSegment;
            each.segment = segment == Ld65Segment::kNoSegment ? -1 : (int) segment;
        }

        m_file.symbols.push_back (std::move (each));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddCSymbols
//
////////////////////////////////////////////////////////////////////////////////

void Ld65DebugFile::AddCSymbols (const Module & module)
{
    for (const Cc65HllSymbol & symbol : module.object->hllSymbols)
    {
        DebugCSymbol  each;

        each.id      = (int) m_file.cSymbols.size();
        each.name    = module.object->GetString (symbol.name);
        each.scope   = module.scopes + (int) symbol.scope;
        each.type    = GetType (*module.object, symbol.type);
        each.storage = DescribeStorage (symbol.flags);
        each.offset  = (int) symbol.offset;
        each.symbol  = (symbol.flags & Cc65Format::kHllHasSymbol) != 0 ? module.symbols + (int) symbol.symbol : -1;

        m_file.cSymbols.push_back (std::move (each));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::GetType
//
//  Each type has one record, whichever modules use it.
//
////////////////////////////////////////////////////////////////////////////////

int Ld65DebugFile::GetType (const Cc65Object & object, uint32_t text)
{
    auto  [entry, isNew] = m_types.try_emplace (object.GetString (text), (int) m_file.types.size());



    if (isNew)
    {
        m_file.types.push_back (entry->first);
    }

    return entry->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::FindExport
//
//  The symbol in the module that defines it, when that module has debug data.
//
////////////////////////////////////////////////////////////////////////////////

int Ld65DebugFile::FindExport (const std::string & name) const
{
    const Ld65Symbol & symbol = m_program.symbols.GetSymbol (m_program.symbols.GetIndex (name));
    int                id     = -1;



    if (symbol.IsDefined() && symbol.definitions.front().module != Ld65Program::kLinkerModule)
    {
        const Module  & module = m_modules[m_positions.at (symbol.definitions.front().module)];
        auto            found  = module.exports.find (name);

        id = found == module.exports.end() ? -1 : found->second;
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::GetReadOrder
//
//  Every module, with those of a library that are not linked.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const Cc65Object *> Ld65DebugFile::GetReadOrder() const
{
    std::vector<const Cc65Object *>  objects;



    for (const Ld65LinkStep & step : m_input.steps)
    {
        if (step.kind == Ld65LinkStep::Kind::Object)
        {
            objects.push_back (&m_input.objects[step.index]);
        }
        else if (step.kind == Ld65LinkStep::Kind::Library)
        {
            for (const Cc65Object & object : m_input.libraries[step.index].modules)
            {
                objects.push_back (&object);
            }
        }
    }

    return objects;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::GetTextOrder
//
////////////////////////////////////////////////////////////////////////////////

std::unordered_map<std::string, size_t> Ld65DebugFile::GetTextOrder (const std::vector<const Cc65Object *> & objects) const
{
    std::unordered_map<std::string, size_t>  order;



    for (const Cc65Object * object : objects)
    {
        for (const std::string & text : object->strings)
        {
            order.try_emplace (text, order.size());
        }
    }

    return order;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddBase
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> Ld65DebugFile::AddBase (const std::vector<uint32_t> & indices, int base)
{
    std::vector<int>  ids;



    for (uint32_t index : indices)
    {
        ids.push_back (base + (int) index);
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::AddSpanBase
//
//  ld65 writes the spans of a line or a scope in reverse order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> Ld65DebugFile::AddSpanBase (const std::vector<uint32_t> & indices, int base)
{
    std::vector<int>  ids = AddBase (indices, base);



    std::ranges::reverse (ids);

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::DescribeAddressSize
//
////////////////////////////////////////////////////////////////////////////////

const char * Ld65DebugFile::DescribeAddressSize (Byte addressSize)
{
    const char * text = "unknown";



    switch (addressSize)
    {
    case Cc65Format::kAddressDefault:   text = "default";   break;
    case Cc65Format::kAddressZeroPage:  text = "zeropage";  break;
    case Cc65Format::kAddressAbsolute:  text = "absolute";  break;
    case Cc65Format::kAddressFar:       text = "far";       break;
    case Cc65Format::kAddressLong:      text = "long";      break;
    default:                                                break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::DescribeScope
//
////////////////////////////////////////////////////////////////////////////////

const char * Ld65DebugFile::DescribeScope (uint32_t type)
{
    const char * text = "";



    switch (type)
    {
    case Cc65Format::kScopeGlobal:  text = "global";  break;
    case Cc65Format::kScopeScope:   text = "scope";   break;
    case Cc65Format::kScopeStruct:  text = "struct";  break;
    case Cc65Format::kScopeEnum:    text = "enum";    break;
    default:                                          break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile::DescribeStorage
//
////////////////////////////////////////////////////////////////////////////////

const char * Ld65DebugFile::DescribeStorage (uint32_t flags)
{
    const char * text = "ext";



    switch (flags & Cc65Format::kHllStorageMask)
    {
    case Cc65Format::kHllAuto:      text = "auto";    break;
    case Cc65Format::kHllRegister:  text = "reg";     break;
    case Cc65Format::kHllStatic:    text = "static";  break;
    default:                                          break;
    }

    return text;
}
