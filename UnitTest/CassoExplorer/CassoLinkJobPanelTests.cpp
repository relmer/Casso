#include "Pch.h"

#include "CassoExplorer/CassoLinkJobDialog.h"
#include "CassoLink/Session/CassoLinkDiskStatus.h"
#include "CassoExplorer/Model/TreeModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkJobPanelTests
//
//  The job window's tabs with two connections' jobs at once: a tab for each,
//  the selected one's page, and a click on the other tab.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkJobPanelTests)
{
public:

    static constexpr const char *  kCPlus = "Apple //c Plus";
    static constexpr const char *  kIIe   = "Apple //e";

    //  A Full Send on the //c Plus over COM3 and a read on the //e over COM4,
    //  both running, `percent` of the way.
    static std::vector<CassoLinkJobView>  MakeViews (int percent)
    {
        LinkOperation  send;
        LinkOperation  read;



        send.kind     = LinkOperationKind::FullSend;
        send.state    = LinkOperationState::Running;
        send.progress = percent;
        read.kind     = LinkOperationKind::ReadDisk;
        read.drive    = 1;
        read.state    = LinkOperationState::Running;
        read.progress = percent;

        return { CassoLinkJobView::Build (send, kCPlus, L"Apple //c Plus", LinkTransport::Serial, L"COM3"),
                 CassoLinkJobView::Build (read, kIIe,   L"Apple //e",      LinkTransport::Serial, L"COM4") };
    }

    //  A press and release at `x` on the tabs.
    static void  ClickTab (CassoLinkJobPanel & panel, LONG x)
    {
        DxuiMouseEvent  ev;



        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = POINT { x, (LONG) (CassoLinkJobPanel::kTabsDip / 2) };
        ev.kind        = DxuiMouseEventKind::Down;
        panel.OnMouse (ev);
        ev.kind        = DxuiMouseEventKind::Up;
        panel.OnMouse (ev);
    }

    static void  LayOut (CassoLinkJobPanel & panel)
    {
        DxuiDpiScaler  scaler;



        panel.Init   (nullptr);
        panel.Layout (RECT { 0, 0, CassoLinkJobDialog::kWidthDip, CassoLinkJobDialog::kHeightDip }, scaler);
    }



    TEST_METHOD (TwoConnections_HaveATabEach_AndTheSelectedOnesPage)
    {
        CassoLinkJobPanel  panel;



        LayOut (panel);
        panel.SetViews (MakeViews (10), kCPlus);

        Assert::IsNotNull (panel.GetSelected());
        Assert::AreEqual  (std::string (kCPlus), panel.GetSelected()->link);
        Assert::AreEqual  (std::wstring (L"Apple //c Plus (COM3)"), panel.GetSelected()->tabLabel);
    }



    //  A job on a 3.5-inch drive draws each of the Apple's drives under its
    //  label from the tree, and its heading has the job's drive by that label.
    TEST_METHOD (AJob_DrawsEveryDrive_WithItsTreeLabel)
    {
        LinkOperation         write;
        LinkTreeEntry         entry;
        LinkTreeEntry::Drive  disk;
        LinkTreeEntry::Drive  unit;
        CassoLinkJobView      view;

        disk.slot  = 6;
        disk.drive = 1;

        unit.isBlockDevice = true;
        unit.isSmartPort   = true;
        unit.isInternal    = true;
        unit.slot          = 5;
        unit.unit          = 1;
        unit.drive         = 3;
        unit.blocks        = 1600;
        unit.kind          = 0x01;

        entry.drives = { disk, unit };

        write.kind  = LinkOperationKind::WriteDisk;
        write.drive = 3;
        write.state = LinkOperationState::Running;

        view = CassoLinkJobView::Build (write, kCPlus, L"Apple //c Plus", LinkTransport::Tcp, L"", &entry);

        Assert::AreEqual (std::wstring (L"Writing to Internal Apple 3.5 (800K) S5,D1"), view.heading);
        Assert::IsTrue   (view.drive.snapshot.present[0], L"the 5.25-inch drive");
        Assert::IsFalse  (view.drive.snapshot.present[1], L"no second 5.25-inch drive");
        Assert::IsTrue   (view.drive.snapshot.present[2], L"the job's 3.5-inch drive");
        Assert::AreEqual (std::wstring (L"5.25 drive (140K) S6,D1"), view.drive.driveNames[0]);
        Assert::AreEqual (std::wstring (L"Internal Apple 3.5 (800K) S5,D1"), view.drive.driveNames[2]);
    }



    TEST_METHOD (AClickOnTheOtherTab_SelectsItsConnection)
    {
        CassoLinkJobPanel  panel;
        std::string        selected;



        LayOut (panel);
        panel.SetViews (MakeViews (10), kCPlus);
        panel.SetOnSelect ([&selected] (const std::string & link) { selected = link; });

        ClickTab (panel, (LONG) (CassoLinkJobPanel::kTabWidthDip * 1.5f));

        Assert::AreEqual (std::string (kIIe), selected, L"the //e's tab reports its connection");
        Assert::AreEqual (std::string (kIIe), panel.GetSelected()->link, L"and its page is shown");
    }



    //  The window sets the views again on each tick, as both jobs go on, and
    //  the tab selected stays selected.
    TEST_METHOD (NewViews_KeepTheSelectedTab_AsBothJobsGo)
    {
        CassoLinkJobPanel  panel;



        std::vector<CassoLinkJobView>  later = MakeViews (60);



        LayOut (panel);
        panel.SetViews (MakeViews (10), kIIe);
        panel.SetViews (later, kIIe);

        Assert::AreEqual (std::string (kIIe), panel.GetSelected()->link);
        Assert::AreEqual (later[1].heading, panel.GetSelected()->heading, L"the //e's newer view");
    }



    //  Once one connection's tab is closed, the panel has the other's page.
    TEST_METHOD (OneTabClosed_ShowsTheOthersPage)
    {
        CassoLinkJobPanel               panel;
        std::vector<CassoLinkJobView>   views = MakeViews (100);



        LayOut (panel);
        panel.SetViews (views, kCPlus);

        views.erase (views.begin());
        panel.SetViews (views, kCPlus);

        Assert::IsNotNull (panel.GetSelected());
        Assert::AreEqual  (std::string (kIIe), panel.GetSelected()->link);
    }
};
