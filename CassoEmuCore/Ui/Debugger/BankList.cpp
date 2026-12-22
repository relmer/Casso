#include "Pch.h"

#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Core/TextEncoding.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/HeatMapOptions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BankList::GetLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BankList::GetLabel (const std::string & word)
{
    DebugAddress  space;
    HRESULT       hr    = S_OK;



    if (word.empty())
    {
        return L"Current view";
    }

    hr = DebugAddress::Parse (word + DebugAddress::kColon + '0', DebugAddress::kColon, space);

    if (FAILED (hr))
    {
        return TextEncoding::NarrowToWide (word);
    }

    switch (space.GetSpace())
    {
    case DebugAddressSpace::System: return L"System bank";
    case DebugAddressSpace::Bank:   return HeatMapOptions::GetBankLabel (HeatMapOptions::MakeNumberedBank (space.GetBank()));
    default:                        return TextEncoding::NarrowToWide (word);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BankList::GetWords
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> BankList::GetWords (const std::vector<DebugMemorySpace> & spaces)
{
    std::vector<std::string>  words = { std::string() };



    for (const DebugMemorySpace & space : spaces)
    {
        if (std::ranges::find (words, space.word) == words.end())
        {
            words.push_back (space.word);
        }
    }

    return words;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BankList::BuildItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> BankList::BuildItems (const std::vector<DebugMemorySpace> & spaces, const GetChosenFn & getChosen, const ChooseFn & choose)
{
    std::vector<DxuiPopupMenuItem>  items;
    std::shared_ptr<DxuiCommand>    command;



    for (const std::string & word : GetWords (spaces))
    {
        command            = DebuggerMenuCommand::Make (GetLabel (word), [choose, word] { choose (word); });
        command->isChecked = [getChosen, word] { return getChosen() == word; };

        items.push_back (DxuiPopupMenuItem::ForCommand (command));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BankList::GetAddressIn
//
////////////////////////////////////////////////////////////////////////////////

Word BankList::GetAddressIn (const std::vector<DebugMemorySpace> & spaces, const std::string & word, Word address)
{
    Word  found = address;



    for (const DebugMemorySpace & space : spaces)
    {
        if (space.word == word && address >= space.first && address <= space.last)
        {
            return address;
        }

        found = (space.word == word) ? space.first : found;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BankList::GetAddressText
//
////////////////////////////////////////////////////////////////////////////////

std::string BankList::GetAddressText (const std::string & word, Word address)
{
    return word.empty() ? std::format ("{:04X}", address) : std::format ("{}{}{:04X}", word, DebugAddress::kColon, address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BankList::GetSeparator
//
//  `/` in the Monitor and GSSquared modes, where `:` is the deposit command,
//  and `:` in the others.
//
////////////////////////////////////////////////////////////////////////////////

char BankList::GetSeparator (CommandMode mode)
{
    return (mode == CommandMode::Monitor || mode == CommandMode::GSSquared) ? DebugAddress::kSlash : DebugAddress::kColon;
}
