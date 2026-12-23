#include "Pch.h"
#include "../EhmTestHelper.h"

#include "CassoExplorer/Model/SearchQuery.h"
#include "Seams/ShellVerbs/Win32ShellSearch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





TEST_CLASS (SearchQueryTests)
{
public:

    TEST_METHOD (ThisPc_HasALabel_AndItsIdRoundTrips)
    {
        std::wstring  scope;
        std::wstring  query;

        Assert::AreEqual (std::wstring (L"Search results in This PC"), SearchQuery::GetLabel (SearchQuery::kThisPc));
        Assert::IsTrue   (SearchQuery::TryParseId (SearchQuery::MakeId (SearchQuery::kThisPc, L"Sixies"), scope, query));
        Assert::AreEqual (std::wstring (SearchQuery::kThisPc), scope);
        Assert::AreEqual (std::wstring (L"Sixies"), query);
    }

    TEST_METHOD (Options_FollowTheQueryInTheId)
    {
        SearchQuery::Options  options;
        std::wstring          scope;
        std::wstring          query;

        Assert::AreEqual (SearchQuery::MakeId (L"C:\\Disks", L"x"), SearchQuery::MakeId (L"C:\\Disks", L"x", options), L"The defaults add nothing");

        Assert::IsTrue   (options.contents, L"File contents is on by default");
        Assert::IsTrue   (SearchQuery::GetOptions (SearchQuery::MakeId (L"C:\\Disks", L"x")).contents);

        options.currentFolder = true;
        options.systemFiles   = false;
        options.contents      = false;

        std::wstring  id = SearchQuery::MakeId (L"C:\\Disks", L"x", options);

        Assert::IsTrue   (SearchQuery::TryParseId (id, scope, query));
        Assert::AreEqual (std::wstring (L"x"), query);
        Assert::IsTrue   (SearchQuery::GetOptions (id).currentFolder);
        Assert::IsFalse  (SearchQuery::GetOptions (id).systemFiles);
        Assert::IsFalse  (SearchQuery::GetOptions (id).zipped);
        Assert::IsFalse  (SearchQuery::GetOptions (id).contents);
    }

    TEST_METHOD (Tokens_ReplaceTheirPropertyAndToggleOff)
    {
        std::wstring  query = SearchQuery::ToggleToken (L"sixies", SearchQuery::kSizeToken, L"tiny");

        Assert::AreEqual (std::wstring (L"sixies size:tiny"), query);
        Assert::IsTrue   (SearchQuery::HasToken (query, SearchQuery::kSizeToken, L"tiny"));

        query = SearchQuery::ToggleToken (query, SearchQuery::kSizeToken, L"huge");
        Assert::AreEqual (std::wstring (L"sixies size:huge"), query);

        query = SearchQuery::ToggleToken (query, SearchQuery::kDateToken, L"this week");
        Assert::AreEqual (std::wstring (L"sixies size:huge datemodified:\"this week\""), query);
        Assert::IsTrue   (SearchQuery::HasToken (query, SearchQuery::kDateToken, L"this week"));
        Assert::AreEqual ((size_t) 1, SearchQuery::GetNameWords (query).size(), L"Only the plain word matches names");

        query = SearchQuery::ToggleToken (query, SearchQuery::kSizeToken, L"huge");
        Assert::AreEqual (std::wstring (L"sixies datemodified:\"this week\""), query);
    }

    TEST_METHOD (Id_CarriesTheFolderAndTheQuery)
    {
        std::wstring  scope;
        std::wstring  query;
        std::wstring  id = SearchQuery::MakeId (L"C:\\Disks", L"kind:document hello");

        Assert::IsTrue   (SearchQuery::IsId (id));
        Assert::IsTrue   (SearchQuery::TryParseId (id, scope, query));
        Assert::AreEqual (std::wstring (L"C:\\Disks"), scope);
        Assert::AreEqual (std::wstring (L"kind:document hello"), query);
        Assert::IsFalse  (SearchQuery::TryParseId (L"C:\\Disks", scope, query), L"A folder is not a search");
        Assert::AreEqual (std::wstring (L"Search results in Disks"), SearchQuery::GetLabel (L"C:\\Disks\\"));
        Assert::AreEqual (std::wstring (L"Search results in C:\\"),  SearchQuery::GetLabel (L"C:\\"));
    }


    TEST_METHOD (Names_MatchEveryPlainWordInAnyCase)
    {
        std::vector<std::wstring>  words = SearchQuery::GetNameWords (L"Hello \"dos 3.3\" kind:document");

        Assert::AreEqual ((size_t) 2, words.size(), L"A quoted phrase is one word, and a property is the index's");
        Assert::IsTrue   (SearchQuery::MatchesName (L"HELLO DOS 3.3 MASTER.dsk", words));
        Assert::IsFalse  (SearchQuery::MatchesName (L"HELLO.dsk", words), L"Every word must appear");
    }

    TEST_METHOD (Scopes_JoinAndSplitAndCasso)
    {
        std::wstring               scope   = SearchQuery::JoinScopes ({ L"C:\\Casso\\Disks", L"D:\\Apple" });
        std::vector<std::wstring>  folders = SearchQuery::SplitScopes (scope);
        std::wstring               parsed;
        std::wstring               query;

        Assert::AreEqual ((size_t) 2, folders.size());
        Assert::AreEqual (std::wstring (L"D:\\Apple"), folders[1]);
        Assert::AreEqual ((size_t) 1, SearchQuery::SplitScopes (L"C:\\Disks").size(), L"One folder is one scope");
        Assert::IsTrue   (SearchQuery::TryParseId (SearchQuery::MakeId (scope, L"hello"), parsed, query));
        Assert::AreEqual (scope, parsed, L"Several folders survive the id");
        Assert::AreEqual (std::wstring (L"Search results in Casso"), SearchQuery::GetLabel (scope));
    }

    TEST_METHOD (Wildcards_MatchTheWholeNameAndLeaveTheIndexOut)
    {
        Assert::IsTrue  (SearchQuery::HasWildcards (L"*paint*"));
        Assert::IsFalse (SearchQuery::HasWildcards (L"paint"));
        Assert::IsTrue  (SearchQuery::MatchesName (L"MousePaint.do", SearchQuery::GetNameWords (L"*paint*")), L"* stands for any run");
        Assert::IsTrue  (SearchQuery::MatchesName (L"MOUSEPAINT",    SearchQuery::GetNameWords (L"*paint")));
        Assert::IsFalse (SearchQuery::MatchesName (L"MousePaint.do", SearchQuery::GetNameWords (L"paint*")), L"and the pattern covers the whole name");
        Assert::IsTrue  (SearchQuery::MatchesName (L"disk1.dsk",     SearchQuery::GetNameWords (L"disk?.dsk")), L"? stands for one character");
        Assert::IsFalse (SearchQuery::MatchesName (L"disk10.dsk",    SearchQuery::GetNameWords (L"disk?.dsk")));
    }

    TEST_METHOD (FindNameMatches_MarksTheRunsOfAWildcard)
    {
        std::vector<std::pair<int, int>>  ranges = SearchQuery::FindNameMatches (L"Wizardry III (Scenario).po", SearchQuery::GetNameWords (L"wiz*scenario"));
        std::vector<std::pair<int, int>>  none   = SearchQuery::FindNameMatches (L"Wizardry III (Scenario).po", SearchQuery::GetNameWords (L"wiz*lode"));

        Assert::AreEqual ((size_t) 2, ranges.size());
        Assert::AreEqual (0,  ranges[0].first);
        Assert::AreEqual (3,  ranges[0].second);
        Assert::AreEqual (14, ranges[1].first);
        Assert::AreEqual (22, ranges[1].second);
        Assert::IsTrue   (none.empty(), L"nothing for a name it doesn't match");
    }

    //  The parts of a name a search marks, as File Explorer highlights them.
    TEST_METHOD (FindNameMatches_MarksWords_AndNothingForAWildcard)
    {
        std::vector<std::pair<int, int>>  plain    = SearchQuery::FindNameMatches (L"JoystickTest.bas", SearchQuery::GetNameWords (L"joystick"));
        std::vector<std::pair<int, int>>  pattern  = SearchQuery::FindNameMatches (L"JoystickTest.bas", SearchQuery::GetNameWords (L"*.bas"));
        std::vector<std::pair<int, int>>  overlaps = SearchQuery::FindNameMatches (L"JoystickTest.bas", SearchQuery::GetNameWords (L"joy stick"));

        Assert::AreEqual ((size_t) 1, plain.size());
        Assert::AreEqual (0, plain[0].first, L"whatever the case of the name");
        Assert::AreEqual (8, plain[0].second);

        Assert::IsTrue (pattern.empty(), L"File Explorer marks no match of *.bas");

        Assert::AreEqual ((size_t) 1, overlaps.size(), L"touching matches merge");
        Assert::AreEqual (0, overlaps[0].first);
        Assert::AreEqual (8, overlaps[0].second);

        Assert::IsTrue (SearchQuery::FindNameMatches (L"HELLO.dsk", SearchQuery::GetNameWords (L"paint")).empty());
    }

    //  A saved search is the query, every kind of item, and each folder on the
    //  disk it covered, escaped for XML.
    TEST_METHOD (SavedSearch_HasTheQueryAndTheFolders)
    {
        std::string  xml = Win32ShellSearch::MakeSavedSearch (L"*.h & <x>", { L"C:\\Repo", L"pc:" });

        Assert::IsTrue (xml.find ("value=\"*.h &amp; &lt;x&gt;\"") != std::string::npos);
        Assert::IsTrue (xml.find ("<include path=\"C:\\Repo\"/>") != std::string::npos);
        Assert::IsTrue (xml.find ("pc:") == std::string::npos, L"This PC has no folder to include");
        Assert::IsTrue (xml.find ("<kind name=\"item\"/>") != std::string::npos);
    }
};
