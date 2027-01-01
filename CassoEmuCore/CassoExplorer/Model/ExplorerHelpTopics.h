#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpTopic
//
//  Casso Explorer's help pages, shown in the help window.
//
////////////////////////////////////////////////////////////////////////////////

enum class ExplorerHelpTopic
{
    Search,
    CassoLink,
    AdtPro,
    DriveTest,
    Count,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpTopics
//
//  Each help page's key, title and markdown. A link to another page is
//  "help:" and its key, as in [Search](help:search). A link to a heading of a
//  page has "#" and the heading's key after that, as in
//  help:drivetest#speed-test.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerHelpTopics
{
public:
    static constexpr std::string_view  kLinkScheme = "help:";

    struct Topic
    {
        ExplorerHelpTopic  id       = ExplorerHelpTopic::Search;
        const char       * key      = "";
        LPCWSTR            title    = L"";
        const char       * markdown = "";
    };

    static std::span<const Topic>  GetTopics    ();
    static const Topic           & GetTopic     (ExplorerHelpTopic id);
    static bool                    TryParseLink (std::string_view url, ExplorerHelpTopic & outId, std::string & outSection);
};
