#include "Pch.h"

#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "Core/TextEncoding.h"
#include "Update/ReleaseNotesFormatter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpTopicsTests
//
//  Casso Explorer's help pages: one per ExplorerHelpTopic, in order, each
//  with a unique key, a title and a page that starts with a heading, and
//  every link between pages leading to a page.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerHelpTopicsTests)
{
public:

    TEST_METHOD (EveryTopic_HasAKeyATitleAndAHeading)
    {
        std::span<const ExplorerHelpTopics::Topic>  topics = ExplorerHelpTopics::GetTopics();
        std::set<std::string>                       keys;
        std::vector<FormattedLine>                  lines;



        Assert::AreEqual ((size_t) ExplorerHelpTopic::Count, topics.size());

        for (size_t i = 0; i < topics.size(); i++)
        {
            Assert::IsTrue (topics[i].id == static_cast<ExplorerHelpTopic> (i));
            Assert::IsTrue (keys.insert (topics[i].key).second);
            Assert::IsTrue (wcslen (topics[i].title) > 0);

            ReleaseNotesFormatter::Format (topics[i].markdown, lines);

            Assert::IsFalse (lines.empty());
            Assert::IsTrue  (lines[0].kind == FormattedLineKind::Heading);
            Assert::AreEqual (1, lines[0].headingLevel);
        }
    }


    TEST_METHOD (EveryHelpLink_LeadsToATopic)
    {
        std::vector<FormattedLine>  lines;
        ExplorerHelpTopic           id    = ExplorerHelpTopic::Count;
        int                         links = 0;



        for (const ExplorerHelpTopics::Topic & topic : ExplorerHelpTopics::GetTopics())
        {
            ReleaseNotesFormatter::Format (topic.markdown, lines);

            for (const FormattedLine & line : lines)
            {
                for (const FormattedRun & run : line.runs)
                {
                    if (run.linkUrl.starts_with (ExplorerHelpTopics::kLinkScheme))
                    {
                        Assert::IsTrue (ExplorerHelpTopics::TryParseLink (run.linkUrl, id), TextEncoding::NarrowToWide (run.linkUrl).c_str());
                        links++;
                    }
                }
            }
        }

        Assert::IsTrue (links > 0);
    }


    TEST_METHOD (TryParseLink_TakesOnlyHelpLinksToKnownTopics)
    {
        ExplorerHelpTopic  id = ExplorerHelpTopic::Count;



        Assert::IsTrue  (ExplorerHelpTopics::TryParseLink ("help:search", id));
        Assert::IsTrue  (id == ExplorerHelpTopic::Search);
        Assert::IsTrue  (ExplorerHelpTopics::TryParseLink ("help:adtpro", id));
        Assert::IsTrue  (id == ExplorerHelpTopic::AdtPro);
        Assert::IsFalse (ExplorerHelpTopics::TryParseLink ("help:nothing", id));
        Assert::IsFalse (ExplorerHelpTopics::TryParseLink ("https://adtpro.com", id));
    }
};
