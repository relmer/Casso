#include "Pch.h"

#include "ExplorerWindowPartsRig.h"
#include "AppleDriveRig.h"
#include "CassoExplorer/Actions/ActionsDriveImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkJobManagerTests
//
//  The offer of a raw capture or a read again, from a read of a FakeApple's
//  disk that has an unreadable sector to the connection's next job.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkJobManagerTests)
{
public:

    static constexpr const char  * kLink = "Test";


    TEST_METHOD (AFailedReadsOffer_IsNotOnTheNextWrite)
    {
        ExplorerWindowPartsRig  rig;



        FailARead (rig);

        rig.linkIo.files["C:\\Images\\in.dsk"] = AppleDriveRig::BuildProDos();

        {
            //  The lock blocks the write until the tabs are built.
            std::lock_guard<std::mutex>    guard (rig.apple.lock);
            std::vector<CassoLinkJobView>  views;

            AssertSucceeded (rig.links->Submit (kLink, [] (CassoLinkSession & session) { return session.WriteDisk (1, "C:\\Images\\in.dsk"); }, nullptr));

            views = rig.parts->linkJobs.BuildViews();

            Assert::AreEqual ((size_t) 1, views.size());
            Assert::IsTrue   (views[0].IsRunning());
            Assert::IsFalse  (views[0].hasOffer, L"a write has nothing to read again");
        }

        Settle (rig);
        Assert::IsFalse (rig.parts->linkJobs.BuildViews().at (0).hasOffer, L"nor once it ends");
    }


private:

    static void  Settle (ExplorerWindowPartsRig & rig)
    {
        Assert::IsTrue (ExplorerWindowPartsRig::WaitFor (rig, [&rig] () { return rig.links->GetPendingJobs().empty(); }), L"the job ends");
    }


    //  A read with an unreadable sector, whose tab then has the offer.
    static void  FailARead (ExplorerWindowPartsRig & rig)
    {
        rig.apple.drives[0]  = AppleDriveRig::BuildDos33();
        rig.apple.drives[1]  = AppleDriveRig::BuildProDos();
        rig.apple.badSectors = { { 4, 2 } };
        rig.apple.holdAt     = 0;

        rig.links->SetLinks (rig.prefs.links);
        rig.browser.SetLinks (rig.links.get());

        AssertSucceeded (rig.actions.GetDriveImages().ReadDiskToImage (kLink, 1, L"C:\\Images\\out.dsk", false, false,
                                                                      [&rig] (const LinkOperation & operation, const std::string & link, int)
                                                                      {
                                                                          rig.parts->linkJobs.SetOffer (link, operation, nullptr, nullptr);
                                                                      }).hr);

        Assert::AreEqual ((size_t) 1, rig.parts->linkJobs.BuildViews().size());

        rig.apple.Release();
        Settle (rig);
        rig.links->RunCompletions();

        Assert::IsTrue (rig.parts->linkJobs.BuildViews().at (0).hasOffer, L"the read that failed has the offer");
    }
};
