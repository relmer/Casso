#include "Pch.h"

#include "../EhmTestHelper.h"
#include "BrowserPartsFixture.h"
#include "CassoExplorer/Browser/Preview/CassoLinkPreviewer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPreviewerTests
//
//  The preview of the Add a CassoLink connection row, and that a row
//  that is not a linked Apple's drive is not previewed as one. A drive and a
//  file read over the link depend on a connection, which has no fake.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkPreviewerTests)
{
public:

    struct Rig
    {
        BrowserPartsFixture  fixture;
        CassoLinkPreviewer   previewer { fixture.parts, fixture.previewParts };

        //  The preview of a CassoLink item, made from a hex preview.
        const PreviewContent & PreviewItem (CatalogRow::CassoLinkItem item)
        {
            CatalogRow  row;

            row.cassoLinkItem = item;

            fixture.preview      = PreviewContent();
            fixture.preview.kind = PreviewContent::Kind::Hex;

            previewer.PreviewCassoLinkItem (row);

            return fixture.preview;
        }
    };


    TEST_METHOD (RowThatIsNotALinkedDrive_IsNotPreviewedAsOne)
    {
        Rig         rig;
        CatalogRow  row;

        row.hostPath = L"C:\\Disks\\a.dsk";

        Assert::IsFalse (rig.previewer.PreviewAppleDrive (row));
        Assert::IsTrue  (rig.fixture.preview.kind == PreviewContent().kind, L"The preview is as it was");
    }


    TEST_METHOD (RowWithNoConnectionsToLinkedDrives_IsNotPreviewedAsADrive)
    {
        Rig         rig;
        CatalogRow  row;

        row.hostPath = L"link:serial:COM3:1:2";

        Assert::IsNull  (rig.fixture.sources.links);
        Assert::IsFalse (rig.previewer.PreviewAppleDrive (row));
    }


    TEST_METHOD (AddMachineItem_PreviewsHowToAddAConnection)
    {
        Rig  rig;

        const PreviewContent &  preview = rig.PreviewItem (CatalogRow::CassoLinkItem::AddMachine);

        Assert::IsTrue   (preview.kind == PreviewContent::Kind::Text);
        Assert::AreEqual (std::wstring (L"Open it to add a connection to an Apple computer: a serial cable, a Wi-Fi modem, or a Casso on TCP."), preview.lines[0]);
    }
};
