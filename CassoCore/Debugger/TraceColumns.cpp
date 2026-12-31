#include "Pch.h"

#include "Debugger/TraceColumns.h"

#include "Debugger/AppleWinText.h"





struct TraceColumns::Text
{
    const char     * word;
    const wchar_t  * title;
};





//  By TraceColumn.
static constexpr TraceColumns::Text  s_kColumns[TraceColumns::kCount] =
{
    { "CYCLES", L"Cycles"      },
    { "PC",     L"PC"          },
    { "BYTES",  L"Bytes"       },
    { "LABEL",  L"Label"       },
    { "INSTR",  L"Instruction" },
    { "REGS",   L"Registers"   },
    { "ACCESS", L"Access"      },
    { "A",      L"A"           },
    { "X",      L"X"           },
    { "Y",      L"Y"           },
    { "SP",     L"SP"          },
    { "FLAGS",  L"Flags"       },
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::TraceColumns
//
////////////////////////////////////////////////////////////////////////////////

TraceColumns::TraceColumns()
{
    for (size_t i = 0; i < kCount; i++)
    {
        m_places[i] = { (TraceColumn) i, i <= (size_t) TraceColumn::Access };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::GetShown
//
////////////////////////////////////////////////////////////////////////////////

std::vector<TraceColumn> TraceColumns::GetShown() const
{
    std::vector<TraceColumn>  shown;



    for (const Place & place : m_places)
    {
        if (place.isShown)
        {
            shown.push_back (place.column);
        }
    }

    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::IsShown
//
////////////////////////////////////////////////////////////////////////////////

bool TraceColumns::IsShown (TraceColumn column) const
{
    return std::ranges::any_of (m_places, [column] (const Place & place) { return place.column == column && place.isShown; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::SetShown
//
////////////////////////////////////////////////////////////////////////////////

bool TraceColumns::SetShown (TraceColumn column, bool isShown)
{
    auto  at = std::ranges::find (m_places, column, &Place::column);



    if (at == m_places.end() || at->isShown == isShown || (!isShown && GetShown().size() == 1))
    {
        return false;
    }

    at->isShown = isShown;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::GetOrder
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> TraceColumns::GetOrder() const
{
    std::vector<size_t>  order;



    for (const Place & place : m_places)
    {
        order.push_back ((size_t) place.column);
    }

    return order;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::SetOrder
//
////////////////////////////////////////////////////////////////////////////////

bool TraceColumns::SetOrder (const std::vector<size_t> & order)
{
    std::vector<size_t>  sorted = order;
    Places               places;



    std::ranges::sort (sorted);

    if (sorted.size() != kCount || sorted.back() != kCount - 1 || std::ranges::adjacent_find (sorted) != sorted.end())
    {
        return false;
    }

    for (size_t i = 0; i < kCount; i++)
    {
        places[i] = { (TraceColumn) order[i], IsShown ((TraceColumn) order[i]) };
    }

    m_places = places;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::GetWord
//
////////////////////////////////////////////////////////////////////////////////

const char * TraceColumns::GetWord (TraceColumn column)
{
    return s_kColumns[(size_t) column].word;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * TraceColumns::GetTitle (TraceColumn column)
{
    return s_kColumns[(size_t) column].title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::FormatShown
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceColumns::FormatShown() const
{
    std::string  text;



    for (TraceColumn column : GetShown())
    {
        text += text.empty() ? "" : ",";
        text += GetWord (column);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::TryParseShown
//
////////////////////////////////////////////////////////////////////////////////

bool TraceColumns::TryParseShown (const std::string & text, TraceColumns & outColumns)
{
    return text.find ('-') == std::string::npos && TryParseAll (text, outColumns);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::FormatAll
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceColumns::FormatAll() const
{
    std::string  text;



    for (const Place & place : m_places)
    {
        text += text.empty()  ? "" : ",";
        text += place.isShown ? "" : "-";
        text += GetWord (place.column);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::TryParseAll
//
//  The words between commas, each a column once and at least one of them
//  visible. The columns the text lacks follow it, hidden, in the default
//  order.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceColumns::TryParseAll (const std::string & text, TraceColumns & outColumns)
{
    std::string         upper = AppleWinText::ToUpper (text);
    std::vector<Place>  places;
    size_t              start = 0;
    size_t              comma = 0;



    while (comma != std::string::npos)
    {
        std::string  word;
        bool         isShown = true;
        size_t       index   = 0;

        comma   = upper.find (',', start);
        word    = upper.substr (start, (comma == std::string::npos) ? std::string::npos : comma - start);
        isShown = !word.starts_with ('-');
        word    = isShown ? word : word.substr (1);
        start   = comma + 1;

        while (index < kCount && word != s_kColumns[index].word)
        {
            index++;
        }

        if (index == kCount || std::ranges::find (places, (TraceColumn) index, &Place::column) != places.end())
        {
            return false;
        }

        places.push_back ({ (TraceColumn) index, isShown });
    }

    if (std::ranges::none_of (places, &Place::isShown))
    {
        return false;
    }

    for (size_t i = 0; i < kCount; i++)
    {
        if (std::ranges::find (places, (TraceColumn) i, &Place::column) == places.end())
        {
            places.push_back ({ (TraceColumn) i, false });
        }
    }

    std::ranges::copy (places, outColumns.m_places.begin());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceColumns::GetTitles
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceColumns::GetTitles() const
{
    std::wstring  text;



    for (TraceColumn column : GetShown())
    {
        text += text.empty() ? L"" : L", ";
        text += GetTitle (column);
    }

    return text;
}
