#include "Pch.h"

#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/OpenViewsText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  OpenViewsText::FormatOpenViews
//
////////////////////////////////////////////////////////////////////////////////

std::string OpenViewsText::FormatOpenViews (const DebuggerViewSnapshot & snapshot)
{
    std::string  text;



    for (int view = 0; view < kMaxCodeViews; view++)
    {
        const std::vector<DebuggerViewSnapshot::CodeLine>  & lines     = snapshot.codeViews[(size_t) view];
        const std::string                                  & space     = snapshot.codeSpace[(size_t) view];
        bool                                                 isWritten = (view == 0) ? !space.empty() : snapshot.codeOpen[(size_t) view];



        //  The TOP line, which the view reopens on exactly. The middle moves
        //  whenever the pane's height does, so saving it would drift.
        if (isWritten && !lines.empty())
        {
            text += std::format (" code{}={}", view + 1, BankList::GetAddressText (space, lines.front().address));
        }
    }

    if (snapshot.followView != 0)
    {
        text += std::format (" follow={}", snapshot.followView + 1);
    }

    for (const DebuggerViewSnapshot::MemoryWindow & window : snapshot.memoryWindows)
    {
        if (window.id >= 2 || !window.space.empty())
        {
            text += std::format (" memory{}={}", window.id, BankList::GetAddressText (window.space, window.first));
        }
    }

    for (const DebuggerViewSnapshot::PanelInfo & panel : snapshot.panels)
    {
        if (panel.open)
        {
            text += " panel=" + panel.id;
        }
    }

    return text.empty() ? text : text.substr (1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenViewsText::TryParseAddress
//
//  A hex address, with a bank's word and a colon ahead of it or not.
//
////////////////////////////////////////////////////////////////////////////////

bool OpenViewsText::TryParseAddress (const std::string & value, std::string & outSpace, Word & outAddress)
{
    size_t       colon  = value.find (DebugAddress::kColon);
    std::string  space  = (colon == std::string::npos) ? std::string() : value.substr (0, colon);
    std::string  digits = (colon == std::string::npos) ? value : value.substr (colon + 1);
    unsigned     number = 0;
    bool         isHex  = !digits.empty() &&
                          std::from_chars (digits.data(), digits.data() + digits.size(), number, 16).ptr == digits.data() + digits.size();



    if (!isHex || number > 0xFFFF || (colon != std::string::npos && space.empty()))
    {
        return false;
    }

    outSpace   = space;
    outAddress = (Word) number;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenViewsText::ParseOpenViews
//
//  Anything this build does not recognize is passed over rather than
//  failing the rest, so a view a later build adds does not cost the others.
//
////////////////////////////////////////////////////////////////////////////////

OpenViewsText::OpenViews OpenViewsText::ParseOpenViews (const std::string & text)
{
    OpenViews           views;
    std::istringstream  in (text);
    std::string         token;



    while (in >> token)
    {
        size_t       equals = token.find ('=');
        std::string  name   = token.substr (0, equals);
        std::string  value  = (equals == std::string::npos) ? std::string() : token.substr (equals + 1);
        std::string  space;
        Word         number = 0;
        bool         isHex  = TryParseAddress (value, space, number);



        if (name == "panel" && !value.empty())
        {
            views.panels.push_back (value);
        }
        else if (name == "follow" && isHex && space.empty() && number >= 1 && number <= kMaxCodeViews)
        {
            views.follow = (int) number - 1;
        }
        else if (name.size() == 5 && name.starts_with ("code") && isHex)
        {
            int  view = name[4] - '1';

            if (view >= (space.empty() ? 1 : 0) && view < kMaxCodeViews)
            {
                views.code[(size_t) view]      = number;
                views.codeSpace[(size_t) view] = space;
            }
        }
        else if (name.size() == 7 && name.starts_with ("memory") && isHex)
        {
            int  window = name[6] - '0';

            if (window >= (space.empty() ? 2 : 1) && window <= kMaxMemoryWindows)
            {
                views.memory[(size_t) (window - 1)]      = number;
                views.memorySpace[(size_t) (window - 1)] = space;
            }
        }
    }

    return views;
}
