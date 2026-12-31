#include "Pch.h"

#include "Ui/Debugger/WatchEdits.h"
#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/MemoryActions.h"
#include "Ui/Debugger/Panes/BasicPanes.h"
#include "Ui/Debugger/WatchActions.h"

#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BasicReferenceText.h"
#include "Debugger/CWatchEvaluator.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/WatchTable.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::GetWatchError
//
//  Text after BASIC must be a variable or an array element as a program
//  writes it. A BASIC variable, and anything once the machine is stopped in
//  a program, is left to the session; otherwise the text, less any `.b` or
//  `.w` suffix, must parse. A name no symbol has yet is a watch all the same,
//  which reads as the symbol once symbols define it.
//
////////////////////////////////////////////////////////////////////////////////

std::string WatchEdits::GetWatchError (const DebuggerViewSnapshot & snapshot, const std::string & typed)
{
    static constexpr std::string_view  kBasic  = "BASIC ";
    std::string                        text;
    std::optional<DebugProcessor>      prefix  = WatchItem::SplitProcessor (typed, text);
    std::string                        name;
    std::string                        error;
    BasicReference                     reference;
    Expression                         parsed;
    HRESULT                            hr           = S_OK;
    bool                               hasLongNames = snapshot.basic.has_value() && snapshot.basic->hasLongNames;



    text.erase (0, std::min (text.size(), text.find_first_not_of (" \t")));
    text.erase (text.find_last_not_of (" \t") + 1);

    if (text.empty())
    {
        return "There is nothing to watch.";
    }

    if (prefix == DebugProcessor::Z80 && !snapshot.hasZ80)
    {
        return "This machine doesn't have a Z80 card.";
    }

    if (text.size() > kBasic.size() && _strnicmp (text.c_str(), kBasic.data(), kBasic.size()) == 0)
    {
        name = text.substr (kBasic.size());
        std::erase (name, ' ');

        return BasicReferenceText::IsReference (name, hasLongNames) ? std::string()
                                                                    : std::string ("BASIC takes a variable or an array element as a program writes it: A, B%, C$, D(3,4) or E(I+1).");
    }

    if (WatchItem::SplitWidth (text, text) != 0)
    {
        hr = DebugExpressionEvaluator::Parse (text, parsed, error);
        return FAILED (hr) ? error : std::string();
    }

    if (BasicProgramFactory::TryParseReference (text, reference) &&
        (text.find_first_of ("$%(") != std::string::npos || (snapshot.basic.has_value() && snapshot.basic->hasValues)))
    {
        return {};
    }

    hr = DebugExpressionEvaluator::Parse (text, parsed, error);

    //  An element with an expression as its subscript, which the session reads
    //  once a BASIC program is running.
    if (FAILED (hr) && BasicReferenceText::IsReference (text, hasLongNames) &&
        (text.substr (0, text.find ('(')).ends_with ('$') || !snapshot.basic.has_value() || BasicWatches::IsStoppedInProgram (snapshot.basic)))
    {
        return {};
    }

    return FAILED (hr) ? error : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::GetWatchEditActions
//
//  Each edit runs as the command anyone could have typed, and is echoed as
//  that command in the console:
//
//    manual watch, expression   the watch moved to the new address, a Z80
//                               one only with the row's prefix
//    manual watch, value        the word written to the watched address,
//                               or R <register> <value> for a register
//    automatic register         R <register> <value>
//    automatic flag             R P with that one bit set or cleared
//    automatic address          the byte written there
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DebuggerAction> WatchEdits::GetWatchEditActions (const DebuggerViewSnapshot & snapshot,
                                                             std::optional<int> watchId, std::optional<int> autoIndex,
                                                             int column, const std::string & typed, CommandMode mode)
{
    static constexpr std::pair<char, Byte>  kFlagBits[] =
    {
        { 'C', 0x01 }, { 'Z', 0x02 }, { 'I', 0x04 }, { 'D', 0x08 }, { 'V', 0x40 }, { 'N', 0x80 },
    };
    std::string  text     = typed;
    std::string  key;
    Word         address  = 0;
    std::string  space;
    auto         oneValue = [] (DebuggerAction action) { action.isOneValue = true; return action; };
    auto         forWatch = [] (DebuggerAction action, const DebuggerViewSnapshot::WatchLine & watch) { action.processor = watch.processor; return action; };



    while (!text.empty() && isspace ((unsigned char) text.back()))  { text.pop_back(); }
    while (!text.empty() && isspace ((unsigned char) text.front())) { text.erase (0, 1); }

    if (text.empty())
    {
        return {};
    }

    if (watchId.has_value())
    {
        for (const DebuggerViewSnapshot::WatchLine & watch : snapshot.watches)
        {
            if (watch.id == *watchId)
            {
                //  A BASIC watch's value is the program's to change.
                return (column == 0)               ? std::vector<DebuggerAction> { WatchActions::GetClearWatch (watch.id, mode), WatchActions::GetAddWatch (text, mode, watch.level, DebugProcessor::M6502) }
                     : !watch.basicName.empty() || !watch.isValueEditable ? std::vector<DebuggerAction> {}
                     : IsRegisterWatch (watch)      ? std::vector<DebuggerAction> { MemoryActions::GetSetRegister (GetUpper (watch.expression), text, mode, watch.processor) }
                     : IsByteWatch (watch)          ? std::vector<DebuggerAction> { oneValue (forWatch (MemoryActions::GetEnterByte (watch.address, text, mode), watch)) }
                     :                               std::vector<DebuggerAction> { oneValue (forWatch (MemoryActions::GetEnterWord (watch.address, text, mode), watch)) };
            }
        }

        return {};
    }

    if (!autoIndex.has_value() || *autoIndex < 0 || *autoIndex >= (int) snapshot.autoWatches.size() || column == 0)
    {
        return {};
    }

    if (snapshot.autoWatches[(size_t) *autoIndex].processor == DebugProcessor::Z80)
    {
        return GetZ80AutoEdit (snapshot, snapshot.autoWatches[(size_t) *autoIndex], text, mode);
    }

    key = snapshot.autoWatches[(size_t) *autoIndex].key;

    if (key.starts_with ("R:"))
    {
        return { MemoryActions::GetSetRegister (key.substr (2), text, mode) };
    }

    if (TryParseKeyAddress (key, space, address))
    {
        return { DebuggerActions::InSpace (oneValue (MemoryActions::GetEnterByte (address, text, mode)), space, mode) };
    }

    //  A flag is 0 or 1 and nothing else; it is written as the whole status
    //  register with that one bit changed.
    if (key.starts_with ("F:") && (text == "0" || text == "1"))
    {
        for (const DebuggerViewSnapshot::RegisterRow & reg : snapshot.registers)
        {
            unsigned  p = 0;

            if (reg.name != "P" || std::from_chars (reg.value.data(), reg.value.data() + reg.value.size(), p, 16).ec != std::errc())
            {
                continue;
            }

            for (const auto & [letter, bit] : kFlagBits)
            {
                if (key[2] == letter)
                {
                    return { MemoryActions::GetSetRegister ("P", (Word) ((text == "1") ? (Byte) (p | bit) : (Byte) (p & ~bit)), mode) };
                }
            }
        }
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::GetZ80AutoEdit
//
//  An automatic watch of the Z80's: a register, a flag as F with that one bit
//  changed, or the byte at an address.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DebuggerAction> WatchEdits::GetZ80AutoEdit (const DebuggerViewSnapshot & snapshot, const DebuggerViewSnapshot::AutoWatchLine & line, const std::string & text, CommandMode mode)
{
    static constexpr size_t      kKindChars = 2;
    std::string                  name       = line.key.substr (kKindChars + DebugProcessorText::GetPrefix (line.processor).size());
    std::vector<DebuggerAction>  actions;
    Word                         value      = 0;
    Byte                         bit        = 0;



    if (line.key.starts_with ("R:"))
    {
        actions.push_back (MemoryActions::GetSetRegister (name, text, mode, line.processor));
    }
    else if (line.key.starts_with ("M:") && TryParseHexWord (name, value))
    {
        actions.push_back (MemoryActions::GetEnterByte (value, text, mode));
        actions.back().processor  = line.processor;
        actions.back().isOneValue = true;
    }
    else if (line.key.starts_with ("F:") && (text == "0" || text == "1") && Z80RegisterNames::TryGetFlag (name[0], bit) && TryGetZ80Flags (snapshot, value))
    {
        actions.push_back (MemoryActions::GetSetRegister ("F", (Word) ((text == "1") ? (value | bit) : (value & ~bit)), mode, line.processor));
    }

    return actions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::TryGetZ80Flags
//
//  F is the low byte of AF in the registers.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchEdits::TryGetZ80Flags (const DebuggerViewSnapshot & snapshot, Word & value)
{
    static constexpr Word  kFlags = 0x00FF;
    auto                   at     = std::ranges::find (snapshot.registers, "AF", &DebuggerViewSnapshot::RegisterRow::name);
    bool                   isRead = at != snapshot.registers.end() && TryParseHexWord (at->value, value);



    value &= kFlags;
    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::GetCEditActions
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DebuggerAction> WatchEdits::GetCEditActions (const CWatchRow & row, const std::string & typed, CommandMode mode, std::string & error)
{
    std::vector<std::pair<CByteTarget, Byte>>  writes;
    std::vector<DebuggerAction>                actions;



    if (!CWatchEvaluator::TryMakeEdit (row, typed, writes, error))
    {
        return actions;
    }

    for (const auto & [target, value] : writes)
    {
        std::string  name = target.reg == CRegisterKind::A ? "A"
                          : target.reg == CRegisterKind::X ? "X"
                          : target.reg == CRegisterKind::Y ? "Y"
                          :                                  "P";

        actions.push_back (target.isRegister ? MemoryActions::GetSetRegister (name, (Word) value, mode)
                                             : MemoryActions::GetEnterByte (target.address, value, mode));
    }

    return actions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::IsRegisterWatch
//
////////////////////////////////////////////////////////////////////////////////

bool WatchEdits::IsRegisterWatch (const DebuggerViewSnapshot::WatchLine & watch)
{
    //  By the watch's kind, not its text: a symbol called X or PC is memory.
    return watch.isRegister;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::IsByteWatch
//
////////////////////////////////////////////////////////////////////////////////

bool WatchEdits::IsByteWatch (const DebuggerViewSnapshot::WatchLine & watch)
{
    std::string  base;



    return watch.basicName.empty() && WatchItem::SplitWidth (watch.expression, base) == 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::GetTypedText
//
////////////////////////////////////////////////////////////////////////////////

std::string WatchEdits::GetTypedText (const DebuggerViewSnapshot::WatchLine & watch)
{
    std::string  text = !watch.expression.empty() ? watch.expression
                      : watch.basicName.empty()   ? std::format ("{:04X}", watch.address)
                      :                             "BASIC " + watch.basicName;



    return DebugProcessorText::GetPrefix (watch.processor) + text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::GetUpper
//
////////////////////////////////////////////////////////////////////////////////

std::string WatchEdits::GetUpper (const std::string & text)
{
    std::string  upper = text;



    std::ranges::transform (upper, upper.begin(), [] (char ch) { return (char) std::toupper ((unsigned char) ch); });
    return upper;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::GetWatchUndo
//
//  The value each kind of edit overwrote, written back the way the edit wrote
//  it. A value the pane could not read -- a soft switch shows "--" -- has
//  nothing to put back, and the edit is then not undoable.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<WatchEdits::WatchUndo> WatchEdits::GetWatchUndo (const DebuggerViewSnapshot & before,
                                                               std::optional<int> watchId,
                                                               std::optional<int> autoIndex, int column,
                                                               CommandMode mode)
{
    WatchUndo    undo;
    Word         value   = 0;
    Word         address = 0;
    std::string  space;



    if (watchId.has_value())
    {
        for (const DebuggerViewSnapshot::WatchLine & watch : before.watches)
        {
            if (watch.id != *watchId)
            {
                continue;
            }

            if (column == 0)
            {
                undo.restoreText = GetTypedText (watch);

                for (const DebuggerViewSnapshot::WatchLine & other : before.watches)
                {
                    undo.movedFromIds.push_back (other.id);
                }

                return undo;
            }

            if (!TryParseHexWord (watch.value, value))
            {
                return std::nullopt;
            }

            undo.actions = { IsRegisterWatch (watch) ? MemoryActions::GetSetRegister (GetUpper (watch.expression), value, mode, watch.processor)
                           : IsByteWatch (watch)     ? MemoryActions::GetEnterByte (watch.address, (Byte) value, mode)
                           :                           MemoryActions::GetEnterWord (watch.address, value, mode) };
            undo.actions[0].processor = watch.processor;
            return undo;
        }

        return std::nullopt;
    }

    if (!autoIndex.has_value() || *autoIndex < 0 || *autoIndex >= (int) before.autoWatches.size() || column == 0)
    {
        return std::nullopt;
    }

    //  An automatic watch's edit and its undo are the same command with the
    //  old value in it -- a flag's, the whole status register as it was.
    const DebuggerViewSnapshot::AutoWatchLine & line = before.autoWatches[(size_t) *autoIndex];

    if (line.processor == DebugProcessor::Z80)
    {
        undo.actions = GetZ80AutoEdit (before, line, line.value, mode);

        return (undo.actions.empty() || !TryParseHexWord (line.value, value)) ? std::nullopt : std::optional<WatchUndo> (undo);
    }

    if (line.key.starts_with ("F:"))
    {
        for (const DebuggerViewSnapshot::RegisterRow & reg : before.registers)
        {
            if (reg.name == "P" && TryParseHexWord (reg.value, value))
            {
                undo.actions = { MemoryActions::GetSetRegister ("P", value, mode) };
                return undo;
            }
        }

        return std::nullopt;
    }

    if (!TryParseHexWord (line.value, value))
    {
        return std::nullopt;
    }

    if (line.key.starts_with ("R:"))
    {
        undo.actions = { MemoryActions::GetSetRegister (line.key.substr (2), value, mode) };
    }
    else if (TryParseKeyAddress (line.key, space, address))
    {
        undo.actions = { DebuggerActions::InSpace (MemoryActions::GetEnterByte (address, (Byte) value, mode), space, mode) };
    }

    return undo.actions.empty() ? std::nullopt : std::optional<WatchUndo> (undo);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::TryParseKeyAddress
//
////////////////////////////////////////////////////////////////////////////////

bool WatchEdits::TryParseKeyAddress (const std::string & key, std::string & space, Word & address)
{
    static constexpr std::string_view  kMemory = "M:";
    std::string                        text    = key.starts_with (kMemory) ? key.substr (kMemory.size()) : std::string();
    size_t                             colon   = text.find (DebugAddress::kColon);



    space = (colon == std::string::npos) ? std::string() : text.substr (0, colon);

    return TryParseHexWord ((colon == std::string::npos) ? text : text.substr (colon + 1), address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::TryParseHexWord
//
//  A value as the panes show it: hex digits and nothing else. A value the
//  pane could not read, such as a soft switch's "--", is not one.
//
////////////////////////////////////////////////////////////////////////////////

bool WatchEdits::TryParseHexWord (const std::string & text, Word & value)
{
    static constexpr unsigned  kMaxWord = 0xFFFF;
    unsigned                   parsed   = 0;
    auto                       result   = std::from_chars (text.data(), text.data() + text.size(), parsed, 16);



    if (text.empty() || result.ec != std::errc() || result.ptr != text.data() + text.size() || parsed > kMaxWord)
    {
        return false;
    }

    value = (Word) parsed;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::NoteMovedWatch
//
//  The engine numbers watches in order and never reuses a number, so the
//  watch a move made is the lowest id the snapshot holds that was not there
//  before. It is noted from the first snapshot that shows it, so a watch
//  removed and another added later is never taken for it.
//
////////////////////////////////////////////////////////////////////////////////

void WatchEdits::NoteMovedWatch (const DebuggerViewSnapshot & now, WatchUndo & undo)
{
    if (!undo.restoreText.has_value() || undo.movedToId.has_value())
    {
        return;
    }

    for (const DebuggerViewSnapshot::WatchLine & watch : now.watches)
    {
        bool  existed = std::find (undo.movedFromIds.begin(), undo.movedFromIds.end(), watch.id) != undo.movedFromIds.end();

        if (!existed && (!undo.movedToId.has_value() || watch.id < *undo.movedToId))
        {
            undo.movedToId = watch.id;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WatchEdits::GetWatchUndoActions
//
//  Nothing yet when the snapshot does not show the watch a move made, so the
//  undo is kept for a later try. A moved watch that has since been removed
//  has nothing left to put back.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::vector<DebuggerAction>> WatchEdits::GetWatchUndoActions (const DebuggerViewSnapshot & now, WatchUndo & undo, CommandMode mode)
{
    if (!undo.restoreText.has_value())
    {
        return undo.actions;
    }

    NoteMovedWatch (now, undo);

    if (!undo.movedToId.has_value())
    {
        return std::nullopt;
    }

    for (const DebuggerViewSnapshot::WatchLine & watch : now.watches)
    {
        if (watch.id == *undo.movedToId)
        {
            return std::vector<DebuggerAction> { WatchActions::GetClearWatch (watch.id, mode), WatchActions::GetAddWatch (*undo.restoreText, mode, watch.level, DebugProcessor::M6502) };
        }
    }

    return std::vector<DebuggerAction> {};
}
