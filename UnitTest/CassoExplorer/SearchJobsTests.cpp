#include "Pch.h"

#include "FakeSearchFolder.h"
#include "Seams/ShellVerbs/SearchJobs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SearchJobsTests
//
//  The background part of a search, with jobs that return rows from memory,
//  and the test that sorts files into those a search can settle from their
//  folder's listing and those it has to read.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SearchJobsTests)
{
public:

    using Items = SearchJobs::Items;

    static constexpr std::chrono::seconds  kLimit { 10 };
    static constexpr size_t                kNoMax = 1000;



    static SearchJobs::Job  MakeRow (const std::wstring & name)
    {
        return [name] (Items & outItems)
        {
            outItems.emplace_back();
            outItems.back().name = name;
        };
    }



    TEST_METHOD (EveryJobsRowsAreFound)
    {
        SearchJobs  jobs (4, {});
        Items       items;

        Assert::IsTrue (jobs.WaitUntilDone (std::chrono::milliseconds (0)), L"no jobs yet");

        for (int i = 0; i < 100; i++)
        {
            jobs.Add (MakeRow (std::to_wstring (i)));
        }

        Assert::IsTrue (jobs.WaitUntilDone (kLimit));
        jobs.TakeFound (kNoMax, items);
        Assert::AreEqual ((size_t) 100, items.size());

        jobs.TakeFound (kNoMax, items);
        Assert::AreEqual ((size_t) 100, items.size(), L"each row is taken once");
    }



    //  The first job's row can be listed while the second is running.
    TEST_METHOD (AFinishedJobsRowsAreFoundBeforeTheRest)
    {
        std::promise<void>        started;
        std::promise<void>        release;
        std::shared_future<void>  released = release.get_future().share();
        SearchJobs                jobs (1, {});
        Items                     items;

        jobs.Add (MakeRow (L"FIRST"));
        jobs.Add ([&started, released] (Items & outItems)
        {
            started.set_value();
            released.wait();
            MakeRow (L"SECOND") (outItems);
        });

        started.get_future().wait();
        jobs.TakeFound (kNoMax, items);

        Assert::AreEqual ((size_t) 1, items.size());
        Assert::AreEqual (std::wstring (L"FIRST"), items[0].name);
        Assert::IsFalse  (jobs.WaitUntilDone (std::chrono::milliseconds (0)));

        release.set_value();

        Assert::IsTrue (jobs.WaitUntilDone (kLimit));
        jobs.TakeFound (kNoMax, items);
        Assert::AreEqual ((size_t) 2, items.size());
    }



    TEST_METHOD (WaitUntilFewerCountsTheRunningJob)
    {
        std::promise<void>        release;
        std::shared_future<void>  released = release.get_future().share();
        SearchJobs                jobs (1, {});

        for (int i = 0; i < 2; i++)
        {
            jobs.Add ([released] (Items &) { released.wait(); });
        }

        Assert::IsTrue  (jobs.WaitUntilFewer (3, std::chrono::milliseconds (0)));
        Assert::IsFalse (jobs.WaitUntilFewer (2, std::chrono::milliseconds (0)));

        release.set_value();
        Assert::IsTrue  (jobs.WaitUntilFewer (1, kLimit));
    }



    TEST_METHOD (AStoppedSearchRunsNoMoreJobs)
    {
        std::atomic<bool>  stopped { true };
        SearchJobs         jobs (2, [&stopped] () { return stopped.load(); });
        Items              items;

        jobs.Add (MakeRow (L"FILE"));

        Assert::IsTrue (jobs.WaitUntilDone (kLimit), L"the job is taken, and not run");
        jobs.TakeFound (kNoMax, items);
        Assert::IsTrue (items.empty());
    }



    TEST_METHOD (RowsPastTheMostAreDropped)
    {
        SearchJobs  jobs (1, {});
        Items       items;

        for (int i = 0; i < 5; i++)
        {
            jobs.Add (MakeRow (L"FILE"));
        }

        Assert::IsTrue (jobs.WaitUntilDone (kLimit));
        jobs.TakeFound (3, items);
        Assert::AreEqual ((size_t) 3, items.size());
    }



    //  Matching first without reading files, and then reading only the files
    //  that need it, finds the same files as reading at once.
    TEST_METHOD (DeferredFilesAndTheRestAreTheWholeSearch)
    {
        FakeSearchFolder  folder;

        folder.Add (L"zork notes.txt", L"a lamp");
        folder.Add (L"maze.txt",       L"zork has a maze");
        folder.Add (L"other.txt",      L"nothing here");
        folder.Add (L"big zork.txt",   L"a lamp", FILE_ATTRIBUTE_ARCHIVE, 5'000'000);

        for (const wchar_t * query : { L"zork", L"-zork", L"zork lamp", L"zork OR nothing", L"NOT lamp", L"size:>1MB", L"content:zork", L"name:zork -content:lamp" })
        {
            Assert::IsTrue (folder.SearchInTwoPasses (query) == folder.Search (query), query);
        }
    }



    TEST_METHOD (AFileItsListingSettlesIsNotRead)
    {
        FakeSearchFolder  folder;

        folder.Add (L"zork.txt", L"a lamp");
        folder.Add (L"maze.txt", L"zork");

        Assert::AreEqual ((size_t) 1, folder.SearchListing (L"zork").size(), L"found by its name");
        Assert::AreEqual (0, folder.GetReadCount());

        Assert::AreEqual ((size_t) 2, folder.SearchInTwoPasses (L"zork").size());
        Assert::AreEqual (1, folder.GetReadCount(), L"only the other file is read");
    }
};
