#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../CassoLink/FakeApple.h"
#include "../CassoLink/InMemoryCassoLinkFolder.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/SiderImageBuilder.h"
#include "CassoExplorer/Actions/ActionsSiderReport.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Session/ISiderReportOutput.h"
#include "CassoLink/Session/SiderReportLink.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportActionsTests
//
//  The Sider report command's parts against FakeApple's Sider over an
//  in-process line: the report's files collected in memory, the whole drive
//  pulled into a fake file system or not, and a cancel. No part writes to
//  the drive.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderReportActionsTests)
{
public:

    static constexpr const wchar_t *  kFolder = L"C:\\Reports";

    //  The report's files, by name.
    struct MemoryOutput : ISiderReportOutput
    {
        std::map<std::string, std::vector<Byte>>  files;

        HRESULT  WriteFile (const std::string & name, std::span<const Byte> bytes) override
        {
            files[name].assign (bytes.begin(), bytes.end());
            return S_OK;
        }
    };

    //  FakeApple at one end of the line, a host at the other, and the
    //  command's job, with a pointer to its output for the checks.
    struct Rig
    {
        FakeApple                             apple;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        InMemoryCassoLinkFolder               folder;
        std::unique_ptr<CassoLinkHost>        host;
        std::unique_ptr<SiderReportLink>      link;
        std::shared_ptr<FakeDiskFileIo>       io     = std::make_shared<FakeDiskFileIo>();
        MemoryOutput                        * output = nullptr;
        std::unique_ptr<ActionsSiderReport>   job;
        double                                now    = 0;

        void  Start()
        {
            SiderReportInfo                info   = { "1.0", "2026-12-06", "serial", "115,200 baud", "1", "6" };
            std::unique_ptr<MemoryOutput>  memory = std::make_unique<MemoryOutput>();

            InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);
            apple.Attach (appleEnd);

            host   = std::make_unique<CassoLinkHost> (pcEnd, folder, [] () { return std::array<Byte, 4> {}; });
            link   = std::make_unique<SiderReportLink> (*host);
            output = memory.get();
            job    = std::make_unique<ActionsSiderReport> (io, std::move (memory), kFolder, info, [this] () { now += 0.5; return now; });

            AssertSucceeded (host->PromptReady());
        }

        std::string  GetText()
        {
            const std::vector<Byte> & bytes = output->files[SiderReport::kTextFile];

            return std::string (bytes.begin(), bytes.end());
        }

        ~Rig()
        {
            apple.Detach();
        }
    };

    static std::vector<Byte>  BuildDefaultDrive()
    {
        std::vector<Byte>  bytes;

        AssertSucceeded (SiderImageBuilder::Build (SiderImageBuilder::DefaultDrive(), bytes));
        return bytes;
    }



    //  Declined: both files are written, and the text has "not pulled".
    TEST_METHOD (Declined_WritesBothFiles_AndSaysTheDriveWasNotPulled)
    {
        Rig  rig;



        rig.apple.siderDisk = BuildDefaultDrive();
        rig.Start();

        AssertSucceeded (rig.job->RunReport (*rig.link, nullptr, nullptr));
        Assert::IsTrue  (rig.job->CanPullWholeDrive(), L"the offer is made");
        AssertSucceeded (rig.job->SkipWholeDrive());

        Assert::IsTrue   (rig.output->files.contains (SiderReport::kTextFile) && rig.output->files.contains (SiderReport::kBinaryFile), L"both files");
        Assert::IsTrue   (rig.GetText().find ("The whole drive was not pulled.") != std::string::npos);
        Assert::IsFalse  (rig.io->files.contains (rig.job->GetImagePath()), L"no image");
        Assert::AreEqual (std::wstring (L"The Sider report is in C:\\Reports."), rig.job->GetFinishText (S_OK));
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  Accepted: the image is the drive, and the text has "pulled" with no
    //  unread sectors.
    TEST_METHOD (Accepted_PullsAnImageEqualToTheDrive)
    {
        Rig  rig;



        rig.apple.siderDisk = BuildDefaultDrive();
        rig.Start();

        AssertSucceeded (rig.job->RunReport (*rig.link, nullptr, nullptr));
        Assert::AreEqual (std::wstring (L"Pull the whole drive too? It is 20 MB and can take a long time."), rig.job->GetOfferText());
        AssertSucceeded (rig.job->PullWholeDrive (*rig.link, nullptr, nullptr));

        Assert::IsTrue   (rig.io->files[rig.job->GetImagePath()] == rig.apple.siderDisk, L"the image is the drive");
        Assert::IsTrue   (rig.GetText().find ("The whole drive was pulled.") != std::string::npos);
        Assert::IsTrue   (rig.GetText().find ("Unread sectors: none") != std::string::npos);
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  A block that fails is zeros in the image, and its two sectors are
    //  listed as unread.
    TEST_METHOD (Accepted_FailedBlock_IsZerosAndItsSectorsAreUnread)
    {
        static constexpr uint32_t  kBad   = 1000;
        static constexpr size_t    kBlock = 512;

        Rig                rig;
        std::vector<Byte>  zeroed;



        rig.apple.siderDisk = BuildDefaultDrive();
        rig.Start();

        AssertSucceeded (rig.job->RunReport (*rig.link, nullptr, nullptr));

        rig.apple.siderBadBlocks.insert (kBad);
        zeroed = rig.apple.siderDisk;
        std::fill_n (zeroed.begin() + (ptrdiff_t) (kBad * kBlock), kBlock, (Byte) 0);

        AssertSucceeded (rig.job->PullWholeDrive (*rig.link, nullptr, nullptr));

        Assert::IsTrue   (rig.io->files[rig.job->GetImagePath()] == zeroed);
        Assert::IsTrue   (rig.job->GetUnreadSectors() == std::vector<uint32_t> { kBad * 2, kBad * 2 + 1 });
        Assert::IsTrue   (rig.GetText().find (std::format ("Unread sectors: {}, {}", kBad * 2, kBad * 2 + 1)) != std::string::npos);
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  A cancel ends the report with the canceled message.
    TEST_METHOD (Canceled_EndsWithTheCanceledMessage)
    {
        Rig      rig;
        HRESULT  hr = S_OK;



        rig.apple.siderDisk = BuildDefaultDrive();
        rig.Start();

        hr = rig.job->RunReport (*rig.link, nullptr, [] () { return true; });

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), hr);
        Assert::AreEqual (std::wstring (L"The Sider report was canceled."), rig.job->GetFinishText (hr));
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  With no Sider, there is no offer, both files are written, and the
    //  message reports that no Sider was found.
    TEST_METHOD (NoSider_WritesTheFiles_AndSaysNoneWasFound)
    {
        Rig  rig;



        rig.Start();

        AssertSucceeded (rig.job->RunReport (*rig.link, nullptr, nullptr));
        Assert::IsFalse (rig.job->CanPullWholeDrive());
        AssertSucceeded (rig.job->SkipWholeDrive());

        Assert::IsTrue   (rig.output->files.contains (SiderReport::kTextFile) && rig.output->files.contains (SiderReport::kBinaryFile), L"both files");
        Assert::AreEqual (std::wstring (L"No Sider was found. The report is in C:\\Reports."), rig.job->GetFinishText (S_OK));
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }
};
