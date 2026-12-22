#include "Pch.h"

#include "Ca65Directives.h"
#include "Ca65Context.h"
#include "Ca65ExprParser.h"
#include "Ca65Files.h"
#include "Ca65Macros.h"
#include "Utils.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::Ca65Directives
//
////////////////////////////////////////////////////////////////////////////////

Ca65Directives::Ca65Directives (Ca65Context & context, Ca65ExprParser & exprs, Ca65Macros & macros, Ca65Files & files) :
    m_context (context),
    m_exprs   (exprs),
    m_macros  (macros),
    m_files   (files)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::Run
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::Run (const Ca65Token & directive)
{
    bool  isDone = TryRunMacro (directive.keyword);



    if (!isDone)
    {
        m_context.tokens.Advance();

        isDone = TryRunSegment   (directive.keyword) ||
                 TryRunSymbol    (directive.keyword) ||
                 TryRunProcessor (directive) ||
                 TryRunMessage   (directive.keyword) ||
                 TryRunFile      (directive.keyword) ||
                 TryRunOption    (directive.keyword);
    }

    if (!isDone)
    {
        m_context.diagnostics.AddError (directive.position, directive.text + " is not valid here");
        m_context.tokens.SkipToEndOfLine();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::TryRunMacro
//
//  These start at the directive. Some read the next token as written.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::TryRunMacro (Ca65Keyword directive)
{
    bool  isOurs = true;



    switch (directive)
    {
        case Ca65Keyword::Macro:
            m_macros.DefineMacro();
            break;

        case Ca65Keyword::Define:
            m_macros.DefineText();
            break;

        case Ca65Keyword::DelMacro:
            m_macros.Remove (false);
            break;

        case Ca65Keyword::Undefine:
            m_macros.Remove (true);
            break;

        case Ca65Keyword::Repeat:
            m_macros.Repeat();
            break;

        case Ca65Keyword::ExitMacro:
            if (m_context.macros.GetActiveCount() > 0)
            {
                m_context.tokens.Advance();
                m_context.macros.RequestExit();
            }
            else
            {
                isOurs = false;
            }

            break;

        case Ca65Keyword::End:
            m_context.tokens.EndSource();
            m_context.tokens.Advance();
            break;

        default:
            isOurs = false;
            break;
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::TryRunSegment
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::TryRunSegment (Ca65Keyword directive)
{
    bool  isOurs = true;



    switch (directive)
    {
        case Ca65Keyword::Code:
            m_context.segments.Use (Ca65Segments::kCode);
            break;

        case Ca65Keyword::RoData:
            m_context.segments.Use (Ca65Segments::kRoData);
            break;

        case Ca65Keyword::Data:
            m_context.segments.Use (Ca65Segments::kData);
            break;

        case Ca65Keyword::Bss:
            m_context.segments.Use (Ca65Segments::kBss);
            break;

        case Ca65Keyword::ZeroPage:
            m_context.segments.Use (Ca65Segments::kZeroPage);
            break;

        case Ca65Keyword::Segment:
            UseSegment();
            break;

        case Ca65Keyword::PushSeg:
            m_context.segments.Push();
            break;

        case Ca65Keyword::PopSeg:
            if (!m_context.segments.TryPop())
            {
                m_context.tokens.ReportHere (".popseg has no .pushseg");
            }

            break;

        case Ca65Keyword::Org:
            SetOrigin();
            break;

        case Ca65Keyword::Reloc:
            m_context.segments.ClearOrigin();
            break;

        default:
            isOurs = false;
            break;
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::UseSegment
//
//  A segment outside the standard ones has an address only in a linker
//  configuration, so it needs an object file. Without one it is an error, and
//  its code goes to CODE so the rest of the source is checked too.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::UseSegment()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    std::string        name   = tokens.Current().text;
    int                index  = m_context.segments.Find (name);
    Ca65AddressSize    size   = Ca65AddressSize::Unknown;



    if (!tokens.TryExpect (Ca65TokenKind::String, "a segment name in quotes"))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    if (index < 0 && !m_context.IsObjectMode())
    {
        m_context.Refuse (Ca65Construct::LinkerSegment, ".segment \"" + name + "\"");
        index = Ca65Segments::kCode;
    }

    tokens.Advance();
    size = m_exprs.ParseOptionalSize();

    if (index < 0)
    {
        index = m_context.segments.GetOrAdd (name, size != Ca65AddressSize::Unknown ? size : Ca65AddressSize::Absolute);
    }
    else if (size != Ca65AddressSize::Unknown && size != m_context.segments.Get (index).addressSize && m_context.IsObjectMode())
    {
        tokens.ReportHere ("The segment was declared with another address size: " + name);
    }

    m_context.segments.Use (index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::SetOrigin
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::SetOrigin()
{
    constexpr int32_t  kMaxAddress = 0xFFFF;
    int32_t            address     = m_exprs.ParseConstant();



    if (address < 0 || address > kMaxAddress)
    {
        m_context.tokens.ReportHere (std::format ("The address must be from $0000 to $FFFF, not {}", address));
    }
    else
    {
        m_context.segments.SetOrigin ((uint32_t) address, m_context.features.orgPerSegment);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::TryRunSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::TryRunSymbol (Ca65Keyword directive)
{
    Ca65Position    position = m_context.tokens.Current().position;
    Ca65Symbol    * symbol   = nullptr;
    bool            isOurs   = true;



    switch (directive)
    {
        case Ca65Keyword::Export:
        case Ca65Keyword::ExportZp:
            LinkSymbols (Linkage::Export, directive == Ca65Keyword::ExportZp);
            break;

        case Ca65Keyword::Import:
        case Ca65Keyword::ImportZp:
            LinkSymbols (Linkage::Import, directive == Ca65Keyword::ImportZp);
            break;

        case Ca65Keyword::Global:
        case Ca65Keyword::GlobalZp:
            LinkSymbols (Linkage::Global, directive == Ca65Keyword::GlobalZp);
            break;

        case Ca65Keyword::AutoImport:
            m_context.symbols.SetAutoImport (ReadSwitch());
            break;

        case Ca65Keyword::ForceImport:
            ForceImport();
            break;

        case Ca65Keyword::Condes:
        case Ca65Keyword::Constructor:
        case Ca65Keyword::Destructor:
        case Ca65Keyword::Interruptor:
            AddCondes (directive);
            break;

        case Ca65Keyword::ReferTo:
            symbol = m_exprs.ParseSymbol();

            if (symbol != nullptr)
            {
                m_context.symbols.AddReference (*symbol, position);
            }

            break;

        case Ca65Keyword::Proc:
            OpenProc();
            break;

        case Ca65Keyword::ScopeStart:
            OpenScope();
            break;

        case Ca65Keyword::EndProc:
        case Ca65Keyword::EndScope:
            CloseScope (directive == Ca65Keyword::EndProc);
            break;

        default:
            isOurs = false;
            break;
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::Refuse
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::Refuse (Ca65Construct construct, const std::string & subject)
{
    m_context.Refuse (construct, subject);
    m_context.tokens.SkipToEndOfLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::LinkSymbols
//
//  A list of symbols for .export, .import, or .global. Each may have an address
//  size after it.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::LinkSymbols (Linkage linkage, bool isZeroPage)
{
    Ca65TokenStream  & tokens   = m_context.tokens;
    Ca65Symbol       * symbol   = nullptr;
    Ca65AddressSize    size     = Ca65AddressSize::Unknown;
    Ca65Position       position;



    do
    {
        if (!tokens.TryExpect (Ca65TokenKind::Identifier, "an identifier"))
        {
            tokens.SkipToEndOfLine();
            return;
        }

        position = tokens.Current().position;
        symbol   = &m_context.symbols.GetOrAdd (m_context.symbols.GetCurrent(), tokens.Current().text);
        tokens.Advance();
        size     = m_exprs.ParseOptionalSize();

        if (size == Ca65AddressSize::Unknown && isZeroPage)
        {
            size = Ca65AddressSize::ZeroPage;
        }

        if (linkage != Linkage::Import && size != Ca65AddressSize::Unknown)
        {
            symbol->exportSize = size;
        }

        if (linkage == Linkage::Export)
        {
            ExportSymbol (*symbol, position);
        }
        else if (linkage == Linkage::Import)
        {
            m_context.symbols.Import (*symbol, size != Ca65AddressSize::Unknown ? size : Ca65AddressSize::Absolute, position);
        }
        else
        {
            m_context.symbols.MakeGlobal (*symbol, size, position);
        }
    }
    while (tokens.TryAccept (Ca65TokenKind::Comma));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::AddFileOption
//
//      .fileopt author|comment|compiler, "text"
//      .fileopt <number>, "text"
//
//  The text is for the object file. The numbers are cc65's.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::AddFileOption()
{
    static const std::map<std::string, Byte>  s_kKeywords =
    {
        { "COMMENT",  (Byte) 0 },
        { "AUTHOR",   (Byte) 1 },
        { "COMPILER", (Byte) 3 },
    };
    constexpr int32_t                             kMaxType = 0xFF;
    Ca65TokenStream                             & tokens   = m_context.tokens;
    std::map<std::string, Byte>::const_iterator   found    = s_kKeywords.end();
    Ca65Context::FileOption                       option;
    int32_t                                       type     = 0;
    bool                                          isRead   = true;
    bool                                          hasText  = false;



    if (tokens.Is (Ca65TokenKind::Identifier))
    {
        found  = s_kKeywords.find (Utils::ToUpperCase (tokens.Current().text));
        isRead = found != s_kKeywords.end();

        if (isRead)
        {
            option.type = found->second;
            tokens.Advance();
        }
        else
        {
            tokens.ReportExpected ("AUTHOR, COMMENT, COMPILER, or a number");
        }
    }
    else
    {
        type        = m_exprs.ParseConstant();
        isRead      = type >= 0 && type <= kMaxType;
        option.type = (Byte) type;

        if (!isRead)
        {
            tokens.ReportHere (std::format ("The option number must be from 0 to {}, not {}", kMaxType, type));
        }
    }

    if (isRead && tokens.TryExpect (Ca65TokenKind::Comma, "a comma"))
    {
        tokens.Advance();
        hasText = tokens.TryExpect (Ca65TokenKind::String, "the option's text in quotes");
    }

    if (!hasText)
    {
        tokens.SkipToEndOfLine();
        return;
    }

    option.text = tokens.Current().text;
    m_context.fileOptions.push_back (option);
    tokens.Advance();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::ForceImport
//
//  An import the linker resolves even when nothing in the source refers to it.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::ForceImport()
{
    Ca65TokenStream  & tokens   = m_context.tokens;
    Ca65Symbol       * symbol   = nullptr;
    Ca65AddressSize    size     = Ca65AddressSize::Unknown;
    Ca65Position       position;



    if (!m_context.IsObjectMode())
    {
        Refuse (Ca65Construct::ForcedImport, ".forceimport");
        return;
    }

    do
    {
        if (!tokens.TryExpect (Ca65TokenKind::Identifier, "an identifier"))
        {
            tokens.SkipToEndOfLine();
            return;
        }

        position = tokens.Current().position;
        symbol   = &m_context.symbols.GetOrAdd (m_context.symbols.GetCurrent(), tokens.Current().text);
        tokens.Advance();
        size     = m_exprs.ParseOptionalSize();

        if (symbol->isImported && !symbol->isForced)
        {
            m_context.diagnostics.AddError (position, "Symbol was imported without .forceimport: " + symbol->name);
        }

        m_context.symbols.Import (*symbol, size != Ca65AddressSize::Unknown ? size : Ca65AddressSize::Absolute, position);
        symbol->isForced = symbol->isImported;
    }
    while (tokens.TryAccept (Ca65TokenKind::Comma));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::AddCondes
//
//  .condes name, type [, priority], and .constructor, .destructor and
//  .interruptor, which are .condes with the type given. The symbol is exported
//  and the linker adds it to the table of that type.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::AddCondes (Ca65Keyword directive)
{
    static const std::map<Ca65Keyword, std::pair<int, const char *>>  s_kTypes =
    {
        { Ca65Keyword::Constructor, { 0,  ".constructor" } },
        { Ca65Keyword::Destructor,  { 1,  ".destructor"  } },
        { Ca65Keyword::Interruptor, { 2,  ".interruptor" } },
        { Ca65Keyword::Condes,      { -1, ".condes"      } },
    };
    constexpr int32_t    kMinPriority     = 1;
    constexpr int32_t    kMaxPriority     = 32;
    constexpr int32_t    kDefaultPriority = 7;
    Ca65TokenStream    & tokens           = m_context.tokens;
    Ca65Position         position         = tokens.Current().position;
    Ca65Symbol         * symbol           = nullptr;
    int                  type             = s_kTypes.at (directive).first;
    int32_t              priority         = kDefaultPriority;



    if (!m_context.IsObjectMode())
    {
        Refuse (Ca65Construct::LinkerTable, s_kTypes.at (directive).second);
        return;
    }

    if (!tokens.TryExpect (Ca65TokenKind::Identifier, "an identifier"))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    symbol = &m_context.symbols.GetOrAdd (m_context.symbols.GetCurrent(), tokens.Current().text);
    tokens.Advance();

    if (type < 0 && (!tokens.TryConsume (Ca65TokenKind::Comma, "a comma") || !TryReadCondesType (type)))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    if (tokens.TryAccept (Ca65TokenKind::Comma))
    {
        priority = m_exprs.ParseConstant();
    }

    if (priority < kMinPriority || priority > kMaxPriority)
    {
        m_context.diagnostics.AddError (position, std::format ("The priority must be from {} to {}, not {}", kMinPriority, kMaxPriority, priority));
    }
    else if (symbol->condes[(size_t) type] != 0 && symbol->condes[(size_t) type] != priority)
    {
        m_context.diagnostics.AddError (position, "Symbol is in this table with another priority: " + symbol->name);
    }
    else
    {
        m_context.symbols.Export (*symbol, position);

        if (symbol->isExported)
        {
            symbol->condes[(size_t) type] = (Byte) priority;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::TryReadCondesType
//
//  A table's type is one of three keywords or a number.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::TryReadCondesType (int & type)
{
    static const std::map<std::string, int>  s_kKeywords =
    {
        { "CONSTRUCTOR", 0 },
        { "DESTRUCTOR",  1 },
        { "INTERRUPTOR", 2 },
    };
    Ca65TokenStream                             & tokens = m_context.tokens;
    std::map<std::string, int>::const_iterator    found  = s_kKeywords.end();
    bool                                          isRead = true;



    if (tokens.Is (Ca65TokenKind::Identifier))
    {
        found  = s_kKeywords.find (Utils::ToUpperCase (tokens.Current().text));
        isRead = found != s_kKeywords.end();

        if (isRead)
        {
            type = found->second;
            tokens.Advance();
        }
        else
        {
            tokens.ReportExpected ("CONSTRUCTOR, DESTRUCTOR, INTERRUPTOR, or a number");
        }
    }
    else
    {
        type   = m_exprs.ParseConstant();
        isRead = type >= 0 && type < (int) Ca65Symbol::kCondesTypes;

        if (!isRead)
        {
            tokens.ReportHere (std::format ("The table type must be from 0 to {}, not {}", Ca65Symbol::kCondesTypes - 1, type));
        }
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::ExportSymbol
//
//  .export name = value defines the symbol too. A size after the name is the
//  size in the export only. The symbol has the size of its value.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::ExportSymbol (Ca65Symbol & symbol, const Ca65Position & position)
{
    bool  isLabel = m_context.tokens.Is (Ca65TokenKind::Assign);



    if (isLabel || m_context.tokens.Is (Ca65TokenKind::Equal))
    {
        m_context.tokens.Advance();
        m_context.Define (symbol, m_exprs.Parse(), Ca65AddressSize::Unknown, isLabel, false, position);
    }

    m_context.symbols.Export (symbol, position);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::OpenProc
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::OpenProc()
{
    Ca65TokenStream  & tokens   = m_context.tokens;
    Ca65Position       position = tokens.Current().position;
    std::string        name     = tokens.Current().text;
    Ca65Symbol       * symbol   = nullptr;
    Ca65AddressSize    size     = Ca65AddressSize::Unknown;
    Ca65Scope        * scope    = nullptr;



    if (!tokens.TryExpect (Ca65TokenKind::Identifier, "a procedure name"))
    {
        tokens.SkipToEndOfLine();
        name = std::format (".proc {}", ++m_unnamedScopes);
    }
    else
    {
        tokens.Advance();
        size = m_exprs.ParseOptionalSize();
    }

    symbol = &m_context.symbols.GetOrAdd (m_context.symbols.GetCurrent(), name);
    m_context.Define (*symbol, m_context.segments.MakeProgramCounter(), size, true, false, position);

    scope               = &m_context.symbols.EnterScope (name, Ca65ScopeKind::Scope, symbol, false, position);
    scope->startSegment = m_context.segments.GetActiveIndex();
    scope->startOffset  = m_context.segments.GetActive().size;
    scope->openSizes    = m_context.segments.GetSizes();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::OpenScope
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::OpenScope()
{
    Ca65TokenStream  & tokens   = m_context.tokens;
    Ca65Position       position = tokens.Current().position;
    std::string        name     = tokens.Current().text;
    Ca65Scope        * scope    = nullptr;



    if (tokens.Is (Ca65TokenKind::Identifier))
    {
        tokens.Advance();
    }
    else
    {
        name = std::format (".scope {}", ++m_unnamedScopes);
    }

    m_exprs.ParseOptionalSize();

    scope               = &m_context.symbols.EnterScope (name, Ca65ScopeKind::Scope, nullptr, m_context.features.mergeScopes, position);
    scope->startSegment = m_context.segments.GetActiveIndex();
    scope->startOffset  = m_context.segments.GetActive().size;
    scope->openSizes    = m_context.segments.GetSizes();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::CloseScope
//
//  The size of a scope is what it added to the segment it started in, or to
//  the first segment it has bytes in. The label of a .proc gets the same size.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::CloseScope (bool isProc)
{
    Ca65Scope  & scope   = m_context.symbols.GetCurrent();
    bool         isMatch = scope.kind == Ca65ScopeKind::Scope && (scope.label != nullptr) == isProc;
    uint32_t     size    = isMatch ? m_context.segments.Get (scope.startSegment).size - scope.startOffset : 0;



    if (!isMatch)
    {
        m_context.tokens.ReportHere (isProc ? ".endproc has no .proc" : ".endscope has no .scope");
        return;
    }

    AddScopeSpans (scope);

    if (size == 0 && !scope.spans.empty())
    {
        size = scope.spans.front().size;
    }

    if (size > 0)
    {
        scope.byteSize = (int32_t) size;
    }

    if (size > 0 && scope.label != nullptr)
    {
        scope.label->byteSize = (int32_t) size;
    }

    m_context.symbols.LeaveScope();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::AddScopeSpans
//
//  One span for each segment that grew while the scope was open. A segment
//  that was added after the scope opened started empty.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::AddScopeSpans (Ca65Scope & scope)
{
    std::vector<uint32_t>  sizes = m_context.segments.GetSizes();
    size_t                 index = 0;
    uint32_t               start = 0;



    for (index = 0; index < sizes.size(); index++)
    {
        start = index < scope.openSizes.size() ? scope.openSizes[index] : 0;

        if (sizes[index] > start)
        {
            scope.spans.push_back ({ (int) index, start, sizes[index] - start });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::TryRunProcessor
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::TryRunProcessor (const Ca65Token & directive)
{
    bool  isOurs = true;



    switch (directive.keyword)
    {
        case Ca65Keyword::P02:
            m_context.processor.Select (Ca65Processor::Model::Mos6502);
            break;

        case Ca65Keyword::Psc02:
            m_context.processor.Select (Ca65Processor::Model::Cmos65SC02);
            break;

        case Ca65Keyword::Pc02:
            m_context.processor.Select (Ca65Processor::Model::Cmos65C02);
            break;

        case Ca65Keyword::PushCpu:
            m_context.processor.Push();
            break;

        case Ca65Keyword::PopCpu:
            if (!m_context.processor.TryPop())
            {
                m_context.tokens.ReportHere (".popcpu has no .pushcpu");
            }

            break;

        case Ca65Keyword::SetCpu:
            SetProcessor();
            break;

        case Ca65Keyword::OtherCpu:
            m_context.diagnostics.AddRefusal (directive.position, Ca65SubsetBoundary::GetRow (Ca65Construct::Processor), directive.text);
            break;

        case Ca65Keyword::RegisterWidth:
            m_context.diagnostics.AddRefusal (directive.position, Ca65SubsetBoundary::GetRow (Ca65Construct::RegisterWidth), directive.text);
            break;

        default:
            isOurs = false;
            break;
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::SetProcessor
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::SetProcessor()
{
    Ca65TokenStream       & tokens = m_context.tokens;
    std::string             name   = tokens.Current().text;
    Ca65Processor::Model    model  = Ca65Processor::Model::Mos6502;



    if (!tokens.TryExpect (Ca65TokenKind::String, "a processor in quotes"))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    if (Ca65Processor::TryParse (Utils::ToUpperCase (name), model))
    {
        m_context.processor.Select (model);
    }
    else
    {
        m_context.Refuse (Ca65Construct::Processor, ".setcpu \"" + name + "\"");
    }

    tokens.Advance();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::TryRunMessage
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::TryRunMessage (Ca65Keyword directive)
{
    bool  isOurs = true;



    switch (directive)
    {
        case Ca65Keyword::Assert:
            AddAssertion();
            break;

        case Ca65Keyword::Error:
        case Ca65Keyword::Fatal:
        case Ca65Keyword::Out:
        case Ca65Keyword::Warning:
            AddMessage (directive);
            break;

        default:
            isOurs = false;
            break;
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::AddAssertion
//
//  .assert condition, action, "message". The condition is checked once every
//  address is known. The ld actions, which the linker checks in cc65, are
//  the same as the others here.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::AddAssertion()
{
    Ca65TokenStream         & tokens    = m_context.tokens;
    Ca65Context::Assertion    assertion;
    std::string               action;
    bool                      isWarning = false;



    assertion.position = tokens.Current().position;
    assertion.expr     = m_exprs.Parse();
    assertion.message       = "Assertion failed";
    assertion.linkerMessage = assertion.message;

    if (!tokens.TryConsume (Ca65TokenKind::Comma, "a comma") || !tokens.TryExpect (Ca65TokenKind::Identifier, "error or warning"))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    action                 = Utils::ToUpperCase (tokens.Current().text);
    assertion.isError      = action == "ERROR" || action == "LDERROR";
    assertion.isLinkerOnly = action.starts_with ("LD");
    isWarning         = action == "WARN" || action == "WARNING" || action == "LDWARN" || action == "LDWARNING";

    if (!assertion.isError && !isWarning)
    {
        tokens.ReportExpected ("error or warning");
        tokens.SkipToEndOfLine();
        return;
    }

    tokens.Advance();

    if (tokens.TryAccept (Ca65TokenKind::Comma) && tokens.TryExpect (Ca65TokenKind::String, "a message in quotes"))
    {
        assertion.message       += ": " + tokens.Current().text;
        assertion.linkerMessage  = tokens.Current().text;
        tokens.Advance();
    }

    m_context.assertions.push_back (assertion);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::AddMessage
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::AddMessage (Ca65Keyword directive)
{
    Ca65TokenStream  & tokens = m_context.tokens;
    std::string        text   = tokens.Current().text;



    if (!tokens.TryExpect (Ca65TokenKind::String, "a message in quotes"))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    if (directive == Ca65Keyword::Out)
    {
        m_context.messages.push_back (text);
    }
    else if (directive == Ca65Keyword::Warning)
    {
        m_context.diagnostics.AddWarning (tokens.Current().position, text);
    }
    else
    {
        tokens.ReportHere (text);
    }

    if (directive == Ca65Keyword::Fatal)
    {
        tokens.EndSource();
    }

    tokens.Advance();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::TryRunFile
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::TryRunFile (Ca65Keyword directive)
{
    bool  isOurs = true;



    switch (directive)
    {
        case Ca65Keyword::Include:
            m_files.Include();
            break;

        case Ca65Keyword::IncBin:
            m_files.IncludeBinary();
            break;

        case Ca65Keyword::MacPack:
            m_files.AddMacroPackage();
            break;

        default:
            isOurs = false;
            break;
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::TryRunOption
//
//  The options for ca65's listing and object files have no effect here.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::TryRunOption (Ca65Keyword directive)
{
    bool  isOurs = true;



    switch (directive)
    {
        case Ca65Keyword::Feature:
            SetFeatures();
            break;

        case Ca65Keyword::Case:
            m_context.features.ignoreCase = !ReadSwitch();
            break;

        case Ca65Keyword::LineCont:
            m_context.features.lineContinuations = ReadSwitch();
            break;

        case Ca65Keyword::LocalChar:
            SetLocalPrefix();
            break;

        case Ca65Keyword::FileOpt:
            AddFileOption();
            break;

        case Ca65Keyword::Dbg:
        case Ca65Keyword::DebugInfo:
        case Ca65Keyword::List:
        case Ca65Keyword::ListBytes:
        case Ca65Keyword::PageLength:
        case Ca65Keyword::Smart:
            m_context.tokens.SkipToEndOfLine();
            break;

        default:
            isOurs = false;
            break;
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::ReadSwitch
//
//  +, on, or nothing is true. - or off is false.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Directives::ReadSwitch()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    std::string        word   = Utils::ToUpperCase (tokens.Current().text);
    bool               isOff  = tokens.Is (Ca65TokenKind::Minus) || word == "OFF";
    bool               isOn   = tokens.Is (Ca65TokenKind::Plus)  || word == "ON" || tokens.IsEndOfLine();



    if (!isOn && !isOff)
    {
        tokens.ReportExpected ("on or off");
        tokens.SkipToEndOfLine();
    }
    else if (!tokens.IsEndOfLine())
    {
        tokens.Advance();
    }

    return !isOff;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::SetFeatures
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::SetFeatures()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    std::string        name;
    Ca65Position       position;
    bool               isOn   = true;



    do
    {
        if (!tokens.TryExpect (Ca65TokenKind::Identifier, "a feature"))
        {
            tokens.SkipToEndOfLine();
            return;
        }

        name     = tokens.Current().text;
        position = tokens.Current().position;
        tokens.Advance();
        isOn     = tokens.Is (Ca65TokenKind::Comma) || ReadSwitch();

        for (char & c : name)
        {
            c = (char) tolower ((Byte) c);
        }

        if (!m_context.features.TrySet (name, isOn))
        {
            m_context.diagnostics.AddError (position, "Unknown feature: " + name);
        }
    }
    while (tokens.TryAccept (Ca65TokenKind::Comma));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Directives::SetLocalPrefix
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Directives::SetLocalPrefix()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    char               prefix = (char) tokens.Current().value;



    if (tokens.TryExpect (Ca65TokenKind::Character, "a character"))
    {
        if (prefix == '@' || prefix == '?')
        {
            m_context.features.localPrefix = prefix;
        }
        else
        {
            tokens.ReportHere ("The prefix for cheap locals must be @ or ?");
        }

        tokens.Advance();
    }
}
