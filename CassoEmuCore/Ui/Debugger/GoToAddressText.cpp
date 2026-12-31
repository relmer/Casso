#include "Pch.h"

#include "Ui/Debugger/GoToAddressText.h"
#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/MemoryGoTo.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GoToAddressText::TryParseGoTo
//
//  PC, a symbol in any case, or a hex address with or without a $. FADD is
//  the symbol while a table that is on has it, and $FADD is the number.
//
////////////////////////////////////////////////////////////////////////////////

bool GoToAddressText::TryParseGoTo (const std::wstring & text, const DebuggerViewSnapshot * snapshot, Word & outAddress)
{
    std::string             typed    = TextEncoding::WideToNarrow (text);
    std::string             digits;
    uint32_t                value    = 0;
    std::from_chars_result  parsed;
    std::optional<Word>     symbol;
    bool                    isMarked = false;
    bool                    isHex    = false;



    typed.erase (0, typed.find_first_not_of (" \t"));
    typed.erase (typed.find_last_not_of (" \t") + 1);
    isMarked = typed.starts_with ('$');
    digits   = isMarked ? typed.substr (1) : typed;

    if (!digits.empty() && digits.size() <= 4)
    {
        parsed = std::from_chars (digits.data(), digits.data() + digits.size(), value, 16);
        isHex  = parsed.ec == std::errc() && parsed.ptr == digits.data() + digits.size();
    }

    if (snapshot != nullptr && _stricmp (typed.c_str(), "PC") == 0)
    {
        outAddress = snapshot->pc;
        return true;
    }

    symbol = isMarked ? std::nullopt : FindSymbol (typed, snapshot, (snapshot != nullptr) ? snapshot->processor : DebugProcessor::M6502);

    if (!symbol.has_value() && !isHex)
    {
        return false;
    }

    outAddress = symbol.value_or ((Word) value);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GoToAddressText::FindSymbol
//
//  A processor's symbol's address, ignoring case. A word that is also a hex number is a
//  symbol only while its table is on, as in the console.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> GoToAddressText::FindSymbol (const std::string & name, const DebuggerViewSnapshot * snapshot, DebugProcessor processor)
{
    std::shared_ptr<const DebuggerViewSnapshot::SymbolsState>  symbols = (snapshot != nullptr) ? snapshot->GetSymbols (processor) : nullptr;
    bool  isHex = !name.empty() && name.size() <= 4 && name.find_first_not_of ("0123456789ABCDEFabcdef") == std::string::npos;



    if (symbols == nullptr)
    {
        return std::nullopt;
    }

    for (const SymbolInfo & symbol : symbols->symbols)
    {
        bool  isOff = std::ranges::any_of (symbols->tables, [&symbol] (const DebuggerViewSnapshot::SymbolTableRow & table)
        {
            return table.id == symbol.table && !table.enabled;
        });



        if (_stricmp (symbol.name.c_str(), name.c_str()) == 0 && !(isHex && isOff))
        {
            return symbol.address;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GoToAddressText::TryParseSpaceGoTo
//
////////////////////////////////////////////////////////////////////////////////

bool GoToAddressText::TryParseSpaceGoTo (
    const std::wstring          & text,
    const DebuggerViewSnapshot  * snapshot,
    std::string                 & outSpace,
    Word                        & outAddress,
    std::wstring                & outError)
{
    std::string  rest  = TextEncoding::WideToNarrow (text);
    std::string  error;
    bool         isOk  = true;



    outSpace.clear();
    outError.clear();

    if (snapshot != nullptr && snapshot->hasBanks)
    {
        isOk = MemoryGoTo::TryTakeSpace (snapshot->spaces, BankList::GetSeparator (snapshot->mode), rest, outSpace, error);
    }

    isOk = isOk && TryParseGoTo (TextEncoding::NarrowToWide (rest), snapshot, outAddress);

    if (isOk && snapshot != nullptr && !outSpace.empty())
    {
        isOk = MemoryGoTo::IsInSpace (snapshot->spaces, outSpace, outAddress, error);
    }

    outError = TextEncoding::NarrowToWide (error);
    return isOk;
}
