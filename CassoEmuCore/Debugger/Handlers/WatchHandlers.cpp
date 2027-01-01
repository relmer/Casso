#include "Pch.h"

#include "Debugger/Handlers/WatchHandlers.h"

#include "Config/IFileSystem.h"
#include "Debugger/AppleWinArgumentForms.h"
#include "Debugger/AppleWinText.h"
#include "Debugger/CSessionWatches.h"
#include "Debugger/CWatchEvaluator.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BasicReferenceText.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Pascal/PascalSessionWatches.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    switch (command.verb)
    {
    case DebugVerb::AddWatch:               Add    (session, command, WatchListKind::Watch, reply);           return true;
    case DebugVerb::ClearWatch:             Clear  (session, command, WatchListKind::Watch, reply);           return true;
    case DebugVerb::DisableWatch:           Enable (session, command, WatchListKind::Watch, false, reply);    return true;
    case DebugVerb::EnableWatch:            Enable (session, command, WatchListKind::Watch, true,  reply);    return true;
    case DebugVerb::ListWatches:            reply.data = MakeList (session, WatchListKind::Watch);            return true;
    case DebugVerb::SaveWatches:            Save   (session, command, WatchListKind::Watch, reply);           return true;

    case DebugVerb::AddZeroPagePointer:     Add    (session, command, WatchListKind::ZeroPage, reply);        return true;
    case DebugVerb::ClearZeroPagePointer:   Clear  (session, command, WatchListKind::ZeroPage, reply);        return true;
    case DebugVerb::DisableZeroPagePointer: Enable (session, command, WatchListKind::ZeroPage, false, reply); return true;
    case DebugVerb::EnableZeroPagePointer:  Enable (session, command, WatchListKind::ZeroPage, true,  reply); return true;
    case DebugVerb::ListZeroPagePointers:   reply.data = MakeList (session, WatchListKind::ZeroPage);         return true;
    case DebugVerb::SaveZeroPagePointers:   Save   (session, command, WatchListKind::ZeroPage, reply);        return true;

    case DebugVerb::AddBookmark:            Add    (session, command, WatchListKind::Bookmark, reply);        return true;
    case DebugVerb::ClearBookmark:          Clear  (session, command, WatchListKind::Bookmark, reply);        return true;
    case DebugVerb::ListBookmarks:          reply.data = MakeList (session, WatchListKind::Bookmark);         return true;
    case DebugVerb::GoToBookmark:           GoTo   (session, command, reply);                                 return true;
    case DebugVerb::SaveBookmarks:          Save   (session, command, WatchListKind::Bookmark, reply);        return true;

    default:                                                                                                   return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::MakeScript
//
//  A clear line, one add per entry with its slot for zero-page pointers,
//  then a disable line for each disabled entry.
//
////////////////////////////////////////////////////////////////////////////////

std::string WatchHandlers::MakeScript (DebugSession & session, WatchListKind kind)
{
    static constexpr const char * kClear[]   = { "WC *", "ZPC *", "BMC *" };
    static constexpr const char * kDisable[] = { "WD", "ZPD", nullptr };
    const WatchTable            & table      = GetTable (session, kind);
    std::string                   script     = std::string (kClear[(int) kind]) + "\n";
    size_t                        index      = 0;



    for (const WatchItem & item : table.GetAll())
    {
        script += MakeDefinition (kind, item) + "\n";
    }

    for (const WatchItem & item : table.GetAll())
    {
        if (!item.enabled && kDisable[(int) kind] != nullptr)
        {
            script += std::format ("{} {}\n", kDisable[(int) kind], kind == WatchListKind::ZeroPage ? item.id : (int) index);
        }

        ++index;
    }

    return script;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::MakeDefinition
//
////////////////////////////////////////////////////////////////////////////////

std::string WatchHandlers::MakeDefinition (WatchListKind kind, const WatchItem & item)
{
    static constexpr const char * kAdd[] = { "WA", "ZP", "BMA" };
    std::string                   line;



    line = (kind == WatchListKind::ZeroPage) ? std::format ("{}{} {}", kAdd[(int) kind], item.id, AppleWinText::FormatAddress (item.address))
         : !item.basicName.empty()           ? std::format ("{} BASIC {}", kAdd[(int) kind], item.basicName)
         : !item.expression.empty()          ? std::format ("{} EXPR {}",  kAdd[(int) kind], item.expression)
         :                                     std::format ("{} {}{}",    kAdd[(int) kind], item.space.FormatPrefix (DebugAddress::kColon), AppleWinText::FormatAddress (item.address));

    return DebugProcessorText::GetPrefix (item.processor) + line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::MakeList
//
//  Each entry is read for its processor, whichever one is current.
//
////////////////////////////////////////////////////////////////////////////////

WatchListData WatchHandlers::MakeList (DebugSession & session, WatchListKind kind, bool isReadingBasic)
{
    WatchListData                  data;
    std::optional<DebugProcessor>  outer;



    data.kind = kind;

    for (const WatchItem & item : GetTable (session, kind).GetAll())
    {
        WatchEntry  entry;



        entry.id         = item.id;
        entry.address    = item.address;
        entry.processor  = item.processor;
        entry.enabled    = item.enabled;
        entry.basicName  = item.basicName;
        entry.expression = item.expression;
        entry.level      = item.level.value_or (ProjectLevel::Machine);
        entry.isRegister = item.kind == WatchItem::Kind::Register;
        entry.space      = item.space;

        outer = session.SetLineProcessor (item.processor);

        if (!item.basicName.empty())
        {
            entry.basicValue = isReadingBasic ? ReadBasicValue (session, item.basicName) : std::nullopt;
        }
        else if (!item.expression.empty())
        {
            ReadTyped (session, item, entry);
        }
        else if (kind != WatchListKind::Bookmark)
        {
            entry.value = PeekWord (session, DebugAddress::MakeInSpace (item.space, item.address), kind);
        }

        session.SetLineProcessor (outer);
        data.entries.push_back (entry);
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::Add
//
//  ZP0-ZP7 and P0-P4 carry a slot in their name and fill it. ZP and ZPA
//  take the lowest free slot, since only ZP0-ZP7 exist to replay a saved
//  pointer; watches and bookmarks take the next id, or for a watch the id
//  one less than the count, when the count is set. The reply lists the
//  entry. With no address nothing is added, and the reply is the list; a
//  watch list then carries the verb a list of watches has.
//
////////////////////////////////////////////////////////////////////////////////

void WatchHandlers::Add (DebugSession & session, const DebugCommand & command, WatchListKind kind, Reply & reply)
{
    WatchTable     & table   = GetTable (session, kind);
    WatchListData    list    = MakeList (session, kind);
    WatchListData    one;
    int              slot    = 0;
    int              id      = 0;
    Word             address = command.a1;
    std::string      name;
    std::string      error;



    if (!command.hasA1)
    {
        if (kind == WatchListKind::Watch)
        {
            reply.verb = DebugVerb::ListWatches;
        }

        reply.data = list;
        return;
    }

    //  A watch's text is resolved here, where the symbols and the program
    //  are: what a typed watch is, a BASIC variable, or the address the text
    //  evaluates to.
    if (kind == WatchListKind::Watch && command.isTypedWatch)
    {
        WatchItem  item;

        if (!TryResolveWatch (session, command.text, item, error))
        {
            reply.SetError (CommandStatus::Error, "invalid arguments", error);
            return;
        }

        id = table.AddTyped (item);
    }
    else if (kind == WatchListKind::Watch && !command.text.empty() && TryGetBasicName (session, command.text, name))
    {
        id = table.AddBasic (name);
    }
    else if (kind == WatchListKind::Watch && !command.text.empty() && !AppleWinArgumentForms::TryEvaluate (command.text, session, address, error))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", error);
        return;
    }
    else if (TryGetSlot (command.sourceName, slot))
    {
        id = table.AddAt (slot, session.MakeCommandAddress (address));
    }
    else if (kind != WatchListKind::ZeroPage)
    {
        id = table.Add (session.MakeCommandAddress (address), session.GetProcessor());
    }
    else if (TryGetFreeSlot (table, slot))
    {
        id = table.AddAt (slot, session.MakeCommandAddress (address));
    }
    else
    {
        reply.SetError (CommandStatus::Error, "no free zero-page pointer", "All eight zero-page pointers are in use.");
        return;
    }

    //  An undone removal adds the watch back under the id it had, which
    //  returns it to its place; ids are never reused, so that one is free
    //  unless the list was cleared since.
    if (kind == WatchListKind::Watch && command.count > 0 && table.TryChangeId (id, (int) command.count - 1))
    {
        id = (int) command.count - 1;
        table.SetNextId (std::max (table.GetNextId(), id + 1));
    }

    list     = MakeList (session, kind);
    one.kind = kind;

    for (const WatchEntry & entry : list.entries)
    {
        if (entry.id == id)
        {
            one.entries.push_back (entry);
        }
    }

    reply.data = one;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::TryResolveWatch
//
//  A typed watch is for the processor its prefix specifies, or for the current
//  one. A BASIC or a C watch is always the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::TryResolveWatch (DebugSession & session, const std::string & text, WatchItem & item, std::string & error)
{
    std::string                    typed;
    DebugProcessor                 processor  = WatchItem::SplitProcessor (text, typed).value_or (session.GetProcessor());
    std::optional<DebugProcessor>  outer;
    bool                           isResolved = false;



    if (processor == DebugProcessor::Z80 && !session.GetTarget().HasZ80())
    {
        error = "This machine doesn't have a Z80 card.";
        return false;
    }

    outer      = session.SetLineProcessor (processor);
    isResolved = TryResolveTyped (session, typed, item, error);
    session.SetLineProcessor (outer);

    item.processor = (item.kind == WatchItem::Kind::Basic || item.kind == WatchItem::Kind::C) ? DebugProcessor::M6502 : processor;
    return isResolved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::TryResolveTyped
//
//  The kind of watch the typed text is, resolved here once: a BASIC
//  variable; a symbol, in the symbol's own case, before a register of the
//  same name, as in an expression; a register; a hex number, an address; a
//  name that is none of these, a symbol not yet loaded, which reads as one
//  once symbols define it; or else an expression, which must parse. A name
//  is never read again as something else. A `.b` or `.w` suffix reads a
//  byte or a word at the address, symbol or expression before it, and stays
//  on the watch's text; a BASIC variable or a register takes none.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::TryResolveTyped (DebugSession & session, const std::string & text, WatchItem & item, std::string & error)
{
    static constexpr std::string_view  kRegisters[] = { "A", "X", "Y", "P", "S", "PC" };
    std::string                    trimmed      = text;
    std::string                    upper;
    std::string                    name;
    std::string                    suffix;
    std::string                    reg;
    int                            width        = 0;
    Expression                     parsed;
    SymbolInfo                     symbol;
    Word                           address      = 0;
    HRESULT                        hr           = S_OK;
    bool                           isName       = false;
    bool                           isZ80        = session.GetProcessor() == DebugProcessor::Z80;
    bool                           isRegister   = false;



    trimmed.erase (0, std::min (trimmed.size(), trimmed.find_first_not_of (" \t")));
    trimmed.erase (trimmed.find_last_not_of (" \t") + 1);

    //  Text with a C variable in it comes before everything else, since a
    //  member called b or w is not a width.
    if (!isZ80 && CSessionWatches::IsCExpression (session, trimmed))
    {
        item.kind       = WatchItem::Kind::C;
        item.expression = trimmed;
        return true;
    }

    //  A Pascal variable can be called A or X, so a listing's variables come
    //  before the registers and symbols too.
    if (PascalSessionWatches::IsExpression (session, trimmed))
    {
        item.kind       = WatchItem::Kind::Pascal;
        item.expression = trimmed;
        return true;
    }

    width   = WatchItem::SplitWidth (trimmed, trimmed);
    suffix  = (width == 1) ? ".b" : (width == 2) ? ".w" : (width == WatchItem::kTextWidth) ? ".s" : "";
    upper   = trimmed;
    std::ranges::transform (upper, upper.begin(), [] (char ch) { return (char) std::toupper ((unsigned char) ch); });

    if (trimmed.empty())
    {
        error = "There is nothing to watch.";
        return false;
    }

    if (width == 0 && TryGetBasicName (session, trimmed, name))
    {
        item.kind      = WatchItem::Kind::Basic;
        item.basicName = name;
        return true;
    }

    if (session.TryResolveSymbol (trimmed, address))
    {
        item.kind       = WatchItem::Kind::Symbol;
        item.expression = (session.GetSymbols().TryFindSymbol (trimmed, symbol) ? symbol.name : trimmed) + suffix;
        item.address    = address;
        return true;
    }

    reg        = upper.starts_with ("@") ? upper.substr (1) : upper;
    isRegister = isZ80 ? Z80RegisterNames::GetMost (reg) != 0 : std::ranges::find (kRegisters, reg) != std::end (kRegisters);

    if (isRegister)
    {
        if (width != 0)
        {
            error = std::format ("A register has no width; remove the {}.", suffix);
            return false;
        }

        item.kind       = WatchItem::Kind::Register;
        item.expression = reg;
        return true;
    }

    if (trimmed.find_first_not_of ("$0123456789ABCDEFabcdef") == std::string::npos && AppleWinArgumentForms::TryEvaluate (trimmed, session, address, error))
    {
        item.kind       = WatchItem::Kind::Address;
        item.address    = address;
        item.expression = (width != 0) ? trimmed + suffix : std::string();
        return true;
    }

    isName = (std::isalpha ((unsigned char) trimmed[0]) || trimmed[0] == '_') &&
             trimmed.find_first_not_of ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.") == std::string::npos;

    if (isName)
    {
        item.kind       = WatchItem::Kind::Symbol;
        item.expression = trimmed + suffix;
        return true;
    }

    if (PascalSessionWatches::HasError (session, trimmed, error))
    {
        return false;
    }

    hr = DebugExpressionEvaluator::Parse (trimmed, parsed, error);

    if (FAILED (hr))
    {
        return false;
    }

    item.kind       = WatchItem::Kind::Expression;
    item.expression = trimmed + suffix;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::ReadTyped
//
//  A register's value, two hex digits or four for PC, which edits as R does;
//  a symbol's word at wherever it now is, in the symbol's case, or its
//  text when a text data block starts there; an expression's value, two
//  digits for a byte read through *, else four. A `.b` or `.w` suffix reads
//  the byte or the word at the address, the symbol or the expression's
//  value, which edits as that byte or word, and `.s` reads the text there.
//  A symbol not loaded, or an expression that does not evaluate, has why as
//  its error. A C watch's value is its first row's, and its rows go with it;
//  a value with no location, or a name out of scope, has why as its error.
//
////////////////////////////////////////////////////////////////////////////////

void WatchHandlers::ReadTyped (DebugSession & session, const WatchItem & item, WatchEntry & entry)
{
    Word         address = 0;
    Word         reg     = 0;
    int32_t      value   = 0;
    std::string  error;
    std::string  base;
    int          width   = WatchItem::SplitWidth (item.expression, base);
    bool         isWord  = false;
    std::string  suffix  = item.expression.substr (base.size());
    SymbolInfo   symbol;
    HRESULT      hr      = S_OK;
    auto         readAt  = [&] (const DebugAddress & at, int as)
    {
        Byte  byte = 0;

        entry.address         = at.GetAddress();
        entry.space           = at;
        entry.isValueEditable = as != WatchItem::kTextWidth;

        if (as == WatchItem::kTextWidth)
        {
            entry.valueText = ReadText (session, at);
        }
        else if (as == 1)
        {
            entry.valueText = TryPeekAt (session, at, byte) ? std::format ("{:02X}", byte) : std::string ("--");
        }
        else
        {
            entry.value = PeekWord (session, at, WatchListKind::Watch);
        }
    };



    entry.isValueEditable = item.kind == WatchItem::Kind::Symbol;

    if (item.kind == WatchItem::Kind::C || item.kind == WatchItem::Kind::Pascal)
    {
        entry.cRows = (item.kind == WatchItem::Kind::C) ? CSessionWatches::Evaluate      (session, item.expression)
                                                        : PascalSessionWatches::Evaluate (session, item.expression, session.GetPascalFrame());

        if (!entry.cRows.empty())
        {
            entry.isValueEditable = CWatchEvaluator::IsValueEditable (entry.cRows[0]);

            if (entry.cRows[0].isError)
            {
                entry.error = entry.cRows[0].value;
            }
            else
            {
                entry.valueText = entry.cRows[0].value;
            }
        }

        return;
    }

    switch (item.kind)
    {
    case WatchItem::Kind::Address:
        readAt (DebugAddress::MakeInSpace (item.space, item.address), width);
        break;

    case WatchItem::Kind::Symbol:
        if (!session.TryResolveSymbol (base, address))
        {
            entry.error           = std::format ("{} is not a symbol.", base);
            entry.isValueEditable = false;
            break;
        }

        entry.expression = (session.GetSymbols().TryFindSymbol (base, symbol) ? symbol.name : base) + suffix;
        readAt (DebugAddress::MakeInSpace (symbol.space, address), (width != 0) ? width : IsTextAt (session, address) ? WatchItem::kTextWidth : 0);
        break;

    case WatchItem::Kind::Register:
        if (session.TryGetRegister (item.expression, reg))
        {
            isWord                = (item.processor == DebugProcessor::Z80) ? Z80RegisterNames::GetMost (item.expression) > 0xFF : item.expression == "PC";
            entry.valueText       = isWord ? std::format ("{:04X}", reg) : std::format ("{:02X}", reg & 0xFF);
            entry.isValueEditable = true;
        }

        break;

    case WatchItem::Kind::Expression:
        hr = DebugExpressionEvaluator::ParseAndEvaluate (base, session, value, error);

        if (FAILED (hr))
        {
            entry.error = error;
            break;
        }

        if (width != 0)
        {
            readAt ((Word) value, width);
            break;
        }

        entry.valueText = item.expression.starts_with ("*") ? std::format ("{:02X}", value & 0xFF) : std::format ("{:04X}", value & 0xFFFF);
        break;

    default:
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::ReadText
//
////////////////////////////////////////////////////////////////////////////////

std::string WatchHandlers::ReadText (DebugSession & session, const DebugAddress & first)
{
    static constexpr Byte  kLowBits    = 0x7F;
    static constexpr Byte  kFirstPrint = 0x20;
    std::string            text        = "\"";
    Byte                   value       = 0;
    size_t                 count       = 0;



    for (uint32_t at = first.GetAddress(); at <= 0xFFFF && count < kMaxTextChars && TryPeekAt (session, DebugAddress::MakeInSpace (first, (Word) at), value) && value != 0; at++, count++)
    {
        value  = (Byte) (value & kLowBits);
        text  += (value >= kFirstPrint && value < kLowBits) ? (char) value : '.';
    }

    return text + ((count == kMaxTextChars) ? "...\"" : "\"");
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::IsTextAt
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::IsTextAt (DebugSession & session, Word address)
{
    DataBlockEntry  block;
    DataOrigin      origin = DataOrigin::None;



    return session.TryFindData (address, block, origin) && block.first == address && block.kind == DataBlockKind::Text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::TryGetBasicName
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::TryGetBasicName (DebugSession & session, const std::string & text, std::string & name)
{
    static constexpr std::string_view  kBasic    = "BASIC ";
    BasicReference                     reference;
    std::string                        trimmed   = text;
    Word                               address   = 0;
    bool                               isForced  = false;
    bool                               isMarked  = false;
    bool                               isLiteral = false;
    std::string                        reason;
    std::unique_ptr<IBasicProgram>     program   = BasicProgramFactory::Create (session, reason);
    bool                               isRunning = IsProgramRunning (session, program.get());



    trimmed.erase (0, std::min (trimmed.size(), trimmed.find_first_not_of (" \t")));
    trimmed.erase (trimmed.find_last_not_of (" \t") + 1);

    isForced = trimmed.size() > kBasic.size() && _strnicmp (trimmed.c_str(), kBasic.data(), kBasic.size()) == 0;
    name     = isForced ? trimmed.substr (kBasic.size()) : trimmed;
    name.erase (0, std::min (name.size(), name.find_first_not_of (" \t")));
    std::erase (name, ' ');

    isLiteral = isRunning ? program->ParseReference (name, reference) : BasicProgramFactory::TryParseReference (name, reference);

    if (!isLiteral && !BasicReferenceText::IsReference (name, isRunning && program->HasLongNames()))
    {
        return false;
    }

    std::ranges::transform (name, name.begin(), [] (char ch) { return (char) std::toupper ((unsigned char) ch); });

    if (isForced)
    {
        return true;
    }

    if (session.GetProcessor() == DebugProcessor::Z80 || session.TryResolveSymbol (name, address))
    {
        return false;
    }

    //  With an expression as a subscript, only a string's name is BASIC's
    //  alone: S(I) can also be C.
    if (!isLiteral)
    {
        return name.substr (0, name.find ('(')).ends_with ('$') || isRunning;
    }

    isMarked = name.find_first_of ("$%&(") != std::string::npos;

    return isMarked || (isRunning && !program->GetValueBytes (reference).empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::ReadBasicValue
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::string> WatchHandlers::ReadBasicValue (DebugSession & session, const std::string & name)
{
    BasicReference                  reference;
    std::optional<std::string>      value;
    std::string                     reason;
    std::unique_ptr<IBasicProgram>  program = BasicProgramFactory::Create (session, reason);
    auto                            read    = [&program] (const BasicReference & each)
    {
        return (each.subscripts.empty() || program->HasValue (each)) ? std::optional<std::string> (program->GetValueText (each)) : std::nullopt;
    };



    if (!IsProgramRunning (session, program.get()) || !BasicReferenceText::TryResolve (name, read, reference, program->HasLongNames()))
    {
        return std::nullopt;
    }

    value = read (reference);
    return (value.has_value() && reference.type == BasicType::String) ? "\"" + *value + "\"" : value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::IsProgramRunning
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::IsProgramRunning (DebugSession & session, const IBasicProgram * program)
{
    return program != nullptr && program->GetCurrentLine().has_value() &&
           !program->IsAtPrompt (session.GetTarget().GetRegisters().sp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::Clear
//
////////////////////////////////////////////////////////////////////////////////

void WatchHandlers::Clear (DebugSession & session, const DebugCommand & command, WatchListKind kind, Reply & reply)
{
    WatchTable  & table = GetTable (session, kind);
    int           id    = (int) command.count;
    WatchItem     item;



    if (command.text == "*")
    {
        table.ClearAll();
        reply.data = MakeList (session, kind);
        return;
    }

    if (command.count > INT_MAX || !table.TryFind (id, item) || !table.TryClear (id))
    {
        SetNoSuch (reply, kind, command.count);
        return;
    }

    reply.data = MessageData { { item.basicName.empty() ? std::format ("Removed {} {} ({}{:04X})", GetNoun (kind), id, DebugProcessorText::GetPrefix (item.processor), item.address)
                                                        : std::format ("Removed {} {} ({})", GetNoun (kind), id, item.basicName) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::Enable
//
////////////////////////////////////////////////////////////////////////////////

void WatchHandlers::Enable (DebugSession & session, const DebugCommand & command, WatchListKind kind, bool enabled, Reply & reply)
{
    WatchTable     & table = GetTable (session, kind);
    int              id    = (int) command.count;
    WatchListData    list;
    WatchListData    one;



    if (command.text == "*")
    {
        for (const WatchItem & item : table.GetAll())
        {
            table.TrySetEnabled (item.id, enabled);
        }

        reply.data = MakeList (session, kind);
        return;
    }

    if (command.count > INT_MAX || !table.TrySetEnabled (id, enabled))
    {
        SetNoSuch (reply, kind, command.count);
        return;
    }

    list     = MakeList (session, kind);
    one.kind = kind;

    for (const WatchEntry & entry : list.entries)
    {
        if (entry.id == id)
        {
            one.entries.push_back (entry);
        }
    }

    reply.data = one;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::GoTo
//
//  BMG # lists the code at the bookmark, for its processor.
//
////////////////////////////////////////////////////////////////////////////////

void WatchHandlers::GoTo (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    WatchItem                      item;
    DisassemblyData                data;
    std::optional<DebugProcessor>  outer;



    if (command.count > INT_MAX || !session.GetBookmarks().TryFind ((int) command.count, item))
    {
        SetNoSuch (reply, WatchListKind::Bookmark, command.count);
        return;
    }

    outer = session.SetLineProcessor (item.processor);
    DataDirectiveHandlers::DisassembleCurrent (session, item.address, std::nullopt, kListLines, data);
    session.SetLineProcessor (outer);
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::Save
//
////////////////////////////////////////////////////////////////////////////////

void WatchHandlers::Save (DebugSession & session, const DebugCommand & command, WatchListKind kind, Reply & reply)
{
    IFileSystem  * files = session.GetHostFiles().GetFileSystem();
    HRESULT        hr    = S_OK;
    size_t         count = 0;



    if (command.text.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("{} takes a file name.", command.sourceName));
        return;
    }

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return;
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (command.text), MakeScript (session, kind));

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (command.text)));
        return;
    }

    count      = GetTable (session, kind).GetAll().size();
    reply.data = MessageData { { std::format ("Saved {} {}{}.", count, count == 1 ? GetNoun (kind) : GetPlural (kind), session.GetHostFiles().GetPathEcho (command.text, "to", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::GetPlural
//
////////////////////////////////////////////////////////////////////////////////

const char * WatchHandlers::GetPlural (WatchListKind kind)
{
    static constexpr const char * kPlurals[] = { "watches", "zero-page pointers", "bookmarks" };



    return kPlurals[(int) kind];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::GetTable
//
////////////////////////////////////////////////////////////////////////////////

WatchTable & WatchHandlers::GetTable (DebugSession & session, WatchListKind kind)
{
    switch (kind)
    {
    case WatchListKind::ZeroPage: return session.GetZeroPage();
    case WatchListKind::Bookmark: return session.GetBookmarks();
    default:                      return session.GetWatches();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::GetNoun
//
////////////////////////////////////////////////////////////////////////////////

const char * WatchHandlers::GetNoun (WatchListKind kind)
{
    static constexpr const char * kNouns[] = { "watch", "zero-page pointer", "bookmark" };



    return kNouns[(int) kind];
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::TryGetSlot
//
//  A name ending in a digit, ZP3 or P1, carries a slot.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::TryGetSlot (const std::string & sourceName, int & slot)
{
    char  last = sourceName.empty() ? '\0' : sourceName.back();



    if (!isdigit ((unsigned char) last))
    {
        return false;
    }

    slot = last - '0';
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::TryGetFreeSlot
//
//  The lowest of the eight zero-page pointer slots that holds nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::TryGetFreeSlot (const WatchTable & table, int & slot)
{
    static constexpr int  kZeroPageSlots = 8;
    WatchItem             item;



    for (slot = 0; slot < kZeroPageSlots; ++slot)
    {
        if (!table.TryFind (slot, item))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::TryPeekAt
//
//  A byte in the address's bank, or in the current view for an address
//  without one.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchHandlers::TryPeekAt (DebugSession & session, const DebugAddress & at, Byte & value)
{
    return at.IsCurrentView() ? session.TryPeek (at.GetAddress(), value) : session.GetTarget().TryPeek (at, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::PeekWord
//
//  No value when either byte cannot be read. A zero-page pointer takes its
//  high byte from within page zero, as (zp) addressing does, so the pointer
//  at $FF reads $FF and $00. An address in a bank reads that bank.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> WatchHandlers::PeekWord (DebugSession & session, const DebugAddress & at, WatchListKind kind)
{
    static constexpr int  kByteBits = 8;
    Word                  address   = at.GetAddress();
    Byte                  low       = 0;
    Byte                  high      = 0;
    Word                  next      = (Word) (address + 1);
    bool                  isRead    = false;



    if (kind == WatchListKind::ZeroPage && address <= 0xFF)
    {
        next = (Word) (next & 0xFF);
    }

    isRead = TryPeekAt (session, at, low) && TryPeekAt (session, DebugAddress::MakeInSpace (at, next), high);

    if (!isRead)
    {
        return std::nullopt;
    }

    return (Word) (low | (high << kByteBits));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchHandlers::SetNoSuch
//
////////////////////////////////////////////////////////////////////////////////

void WatchHandlers::SetNoSuch (Reply & reply, WatchListKind kind, uint32_t id)
{
    reply.SetError (CommandStatus::Error, std::string ("no such ") + GetNoun (kind),
                    std::format ("There is no {} #{}.", GetNoun (kind), id));
}
