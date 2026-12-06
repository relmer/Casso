#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/LinkDiskChoices.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoicesTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LinkDiskChoicesTests)
{
public:

    TEST_METHOD (Build_ListsTheDisksInOrder)
    {
        std::vector<LinkDiskChoices::Choice>  choices = LinkDiskChoices::Build (LinkTransport::Serial, LinkDiskChoices::Target::ImageFile);

        Assert::AreEqual ((size_t) 3, choices.size());
        Assert::IsTrue   (choices[0].kind == LinkDiskChoices::Kind::AppleIIBoot);
        Assert::IsTrue   (choices[1].kind == LinkDiskChoices::Kind::ProDosVirtualDrives);
        Assert::IsTrue   (choices[2].kind == LinkDiskChoices::Kind::Apple3Boot);
    }



    TEST_METHOD (Build_SerialToAFloppy_EnablesEveryDisk)
    {
        for (const LinkDiskChoices::Choice & choice : LinkDiskChoices::Build (LinkTransport::Serial, LinkDiskChoices::Target::FloppyDrive))
        {
            Assert::IsTrue (choice.enabled);
            Assert::IsTrue (choice.reason.empty());
        }
    }



    TEST_METHOD (Build_Cassette_DisablesEveryDiskWithAReason)
    {
        std::vector<LinkDiskChoices::Choice>  choices = LinkDiskChoices::Build (LinkTransport::Cassette, LinkDiskChoices::Target::ImageFile);

        for (const LinkDiskChoices::Choice & choice : choices)
        {
            Assert::IsFalse (choice.enabled);
            Assert::IsFalse (choice.reason.empty());
        }

        Assert::AreEqual (-1, LinkDiskChoices::FindFirstEnabled (choices));
    }



    TEST_METHOD (Build_BlockDrive_DisablesTheAppleIIIDisk)
    {
        std::vector<LinkDiskChoices::Choice>  choices = LinkDiskChoices::Build (LinkTransport::Serial, LinkDiskChoices::Target::BlockDrive);

        Assert::IsTrue  (choices[0].enabled);
        Assert::IsTrue  (choices[1].enabled);
        Assert::IsFalse (choices[2].enabled);
        Assert::IsFalse (choices[2].reason.empty());
    }



    TEST_METHOD (IsSizeExtension_MatchesTheSizesFileTypes)
    {
        Assert::IsTrue  (LinkDiskChoices::IsSizeExtension (LinkDiskChoices::Size::Disk525, L"C:\\a.NIB"));
        Assert::IsTrue  (LinkDiskChoices::IsSizeExtension (LinkDiskChoices::Size::Disk35,  L"C:\\a.dc42"));
        Assert::IsFalse (LinkDiskChoices::IsSizeExtension (LinkDiskChoices::Size::Disk35,  L"C:\\a.dsk"));
        Assert::IsFalse (LinkDiskChoices::IsSizeExtension (LinkDiskChoices::Size::Disk525, L"C:\\a"));
        Assert::IsFalse (LinkDiskChoices::CanBeSize (LinkDiskChoices::Kind::Apple3Boot, LinkDiskChoices::Size::Disk35));
    }



    TEST_METHOD (Build_WifiModem_OffersEveryDisk)
    {
        std::vector<LinkDiskChoices::Choice>  choices = LinkDiskChoices::Build (LinkTransport::WifiModem, LinkDiskChoices::Target::ImageFile);

        Assert::IsTrue (choices[0].enabled);
        Assert::IsTrue (choices[1].enabled);
        Assert::IsTrue (choices[2].enabled);
    }



    TEST_METHOD (Build_Uthernet_OffersTheProDosDiskButNotSos)
    {
        std::vector<LinkDiskChoices::Choice>  choices = LinkDiskChoices::Build (LinkTransport::Uthernet, LinkDiskChoices::Target::ImageFile);

        Assert::IsTrue  (choices[0].enabled);
        Assert::IsTrue  (choices[1].enabled);
        Assert::IsFalse (choices[2].enabled);
    }



    TEST_METHOD (Build_Emulated_OffersTheProDosDiskButNotSos)
    {
        std::vector<LinkDiskChoices::Choice>  choices = LinkDiskChoices::Build (LinkTransport::Emulated, LinkDiskChoices::Target::ImageFile);

        Assert::IsTrue  (choices[1].enabled);
        Assert::IsFalse (choices[2].enabled);
    }



    TEST_METHOD (FindFirstEnabled_PassesOverDisabledChoices)
    {
        std::vector<LinkDiskChoices::Choice>  choices = LinkDiskChoices::Build (LinkTransport::Serial, LinkDiskChoices::Target::ImageFile);

        choices[0].enabled = false;

        Assert::AreEqual (1, LinkDiskChoices::FindFirstEnabled (choices));
    }



    TEST_METHOD (NeedsUsersDisk_OnlyForProDosAndSos)
    {
        Assert::IsFalse (LinkDiskChoices::NeedsUsersDisk (LinkDiskChoices::Kind::AppleIIBoot));
        Assert::IsTrue  (LinkDiskChoices::NeedsUsersDisk (LinkDiskChoices::Kind::ProDosVirtualDrives));
        Assert::IsTrue  (LinkDiskChoices::NeedsUsersDisk (LinkDiskChoices::Kind::Apple3Boot));
    }
};
