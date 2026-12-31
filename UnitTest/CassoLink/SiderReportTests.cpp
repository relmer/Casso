#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeApple.h"
#include "InMemoryCassoLinkFolder.h"
#include "../EmuTests/SiderImageBuilder.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Session/ISiderReportOutput.h"
#include "CassoLink/Session/SiderReport.h"
#include "CassoLink/Session/SiderReportLink.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Partitions/PartitionLayout.h"
#include "Update/ZipArchive.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportTests
//
//  The Sider report against FakeApple's Sider over an in-process line, its
//  files collected in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderReportTests)
{
public:

    //  The report's files, by name.
    struct MemoryOutput : ISiderReportOutput
    {
        std::map<std::string, std::vector<Byte>>  files;

        HRESULT  WriteFile (const std::string & name, std::span<const Byte> bytes) override
        {
            files[name].assign (bytes.begin(), bytes.end());
            return S_OK;
        }

        std::string  GetText()
        {
            const std::vector<Byte> & bytes = files[SiderReport::kTextFile];

            return std::string (bytes.begin(), bytes.end());
        }
    };

    //  FakeApple at one end of the line, a host at the other, and a clock
    //  that advances half a second each time it is read.
    struct Rig
    {
        FakeApple                             apple;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;
        InMemoryCassoLinkFolder               folder;
        std::unique_ptr<CassoLinkHost>        host;
        std::unique_ptr<SiderReportLink>      link;
        MemoryOutput                          output;
        double                                now = 0;

        void  Start()
        {
            InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);
            apple.Attach (appleEnd);

            host = std::make_unique<CassoLinkHost> (pcEnd, folder, [] () { return std::array<Byte, 4> {}; });
            link = std::make_unique<SiderReportLink> (*host);

            AssertSucceeded (host->PromptReady());
        }

        HRESULT  Run()
        {
            SiderReportInfo  info = { "1.0", "2026-12-06", "serial", "115,200 baud", "1", "6" };
            SiderReport      report (*link, output, info, [this] () { now += 0.5; return now; });

            return report.Run();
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

    //  The text from a heading's line to the next heading's, or to the end.
    static std::string  GetSection (const std::string & text, const std::string & heading)
    {
        size_t  start = text.find ("\r\n" + heading + "\r\n");
        size_t  end   = std::string::npos;

        if (text.starts_with (heading + "\r\n"))
        {
            start = 0;
        }

        Assert::AreNotEqual (std::string::npos, start, TextEncoding::NarrowToWide (heading).c_str());

        end = text.find ("\r\n\r\n", start + 2);
        return text.substr (start, end == std::string::npos ? std::string::npos : end - start);
    }

    static std::vector<SiderReportEntry>  ReadEntries (MemoryOutput & output)
    {
        std::vector<SiderReportEntry>  entries;

        AssertSucceeded (SiderReport::ReadEntries (output.files[SiderReport::kBinaryFile], entries));
        return entries;
    }



    //  Every section in order, and a "found" line for each partition the
    //  table has.
    TEST_METHOD (DefaultDrive_HasEverySectionInOrder_AndFindsEachPartition)
    {
        static const char * const  kHeadings[] = { "Report", "Slots", "Card", "Status register", "Drive", "Partitions", "Alternate tracks", "Timing" };

        Rig                                rig;
        std::string                        text;
        std::string                        partitions;
        std::unique_ptr<MemoryBlockStore>  store;
        PartitionLayoutKind                kind  = PartitionLayoutKind::None;
        std::vector<Partition>             tablePartitions;
        size_t                             at    = 0;
        size_t                             found = 0;



        rig.apple.siderDisk = BuildDefaultDrive();
        rig.Start();

        AssertSucceeded (rig.Run());

        text = rig.output.GetText();
        Logger::WriteMessage (text.c_str());

        for (const char * heading : kHeadings)
        {
            size_t  next = text.find (std::string (heading) + "\r\n", at);

            Assert::AreNotEqual (std::string::npos, next, TextEncoding::NarrowToWide (heading).c_str());
            at = next;
        }

        AssertSucceeded (SiderImageBuilder::BuildStore (SiderImageBuilder::DefaultDrive(), store));
        AssertSucceeded (PartitionLayout::Detect (*store, kind, tablePartitions));
        Assert::IsTrue (kind == PartitionLayoutKind::Sider);
        Assert::IsFalse (tablePartitions.empty());

        partitions = GetSection (text, "Partitions");

        for (size_t line = partitions.find (", sector "); line != std::string::npos; line = partitions.find (", sector ", line + 1))
        {
            found++;
        }

        Assert::AreEqual (tablePartitions.size(), found, L"a line for each partition");
        Assert::AreEqual (tablePartitions.size(), (size_t) std::count_if (tablePartitions.begin(), tablePartitions.end(), [&] (const Partition & p)
        {
            return partitions.find (p.name + ", sector " + std::to_string ((uint64_t) p.firstBlock * 2) + ", " + std::to_string (p.blockCount) + " blocks: found") != std::string::npos;
        }), L"each partition found");

        Assert::IsTrue (GetSection (text, "Drive").find ("Cylinders: 612") != std::string::npos);
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  A failing alternate track has its error and sense bytes, and the
    //  report goes on to the timing.
    TEST_METHOD (FailingAlternateTrack_IsListedWithItsSense_AndTheReportGoesOn)
    {
        static constexpr uint32_t  kTrack = 612 * 4 - 24 + 6;

        Rig          rig;
        std::string  alternates;



        rig.apple.siderDisk  = BuildDefaultDrive();
        rig.apple.siderSense = { 0x11, 0x22, 0x33, 0x44 };
        rig.apple.siderBadBlocks.insert (kTrack * 16);
        rig.Start();

        AssertSucceeded (rig.Run());

        alternates = GetSection (rig.output.GetText(), "Alternate tracks");
        Logger::WriteMessage (alternates.c_str());

        Assert::IsTrue (alternates.find (std::format ("Track {}: error $27 at sector {}, sense 11 22 33 44", kTrack, kTrack * 32)) != std::string::npos);
        Assert::IsTrue (alternates.find (std::format ("Track {}: read", kTrack + 1)) != std::string::npos);
        Assert::IsTrue (GetSection (rig.output.GetText(), "Timing").find ("Blocks: 256") != std::string::npos);
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  With no Sider card, the report has the Report and Slots sections and
    //  ends.
    TEST_METHOD (NoSiderCard_EndsAfterTheSlots)
    {
        Rig          rig;
        std::string  text;



        rig.Start();

        AssertSucceeded (rig.Run());

        text = rig.output.GetText();

        Assert::IsTrue  (text.starts_with ("Report\r\n"));
        Assert::IsTrue  (text.find ("\r\nSlots\r\n") != std::string::npos);
        Assert::IsTrue  (text.find ("No Sider was found") != std::string::npos);
        Assert::IsTrue  (text.find ("\r\nCard\r\n") == std::string::npos);
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  A ROM other than the known one is reported with its CRC-32 and SHA-1.
    TEST_METHOD (UnknownRom_IsReportedWithItsCrcAndSha1)
    {
        Rig          rig;
        std::string  card;



        rig.apple.siderDisk = BuildDefaultDrive();

        for (size_t i = 0; i < rig.apple.siderRom.size(); i++)
        {
            rig.apple.siderRom[i] = (Byte) (i * 13 + 5);
        }

        rig.Start();

        AssertSucceeded (rig.Run());

        card = GetSection (rig.output.GetText(), "Card");
        Logger::WriteMessage (card.c_str());

        Assert::IsTrue (card.find ("This is an unknown ROM.") != std::string::npos);
        Assert::IsTrue (card.find (std::format ("ROM CRC-32: {:08x}", ZipArchive::ComputeCrc32 (rig.apple.siderRom))) != std::string::npos);
        Assert::IsTrue (card.find ("ROM SHA-1: ") != std::string::npos);
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  A drive without the boot text has a hex dump of sectors 0 and 1.
    TEST_METHOD (DriveWithNoTable_HasAHexDumpOfSectors0And1)
    {
        static constexpr size_t  kBlocks = 1024;

        Rig          rig;
        std::string  drive;



        rig.apple.siderDisk.assign (kBlocks * 512, 0x5A);
        rig.Start();

        AssertSucceeded (rig.Run());

        drive = GetSection (rig.output.GetText(), "Drive");
        Logger::WriteMessage (drive.c_str());

        Assert::IsTrue (drive.find ("Sector 0 was not recognized") != std::string::npos);
        Assert::IsTrue (drive.find ("Sector 0:") != std::string::npos);
        Assert::IsTrue (drive.find ("Sector 1:") != std::string::npos);
        Assert::IsTrue (drive.find ("00F0: 5A 5A") != std::string::npos);
        Assert::IsTrue (GetSection (rig.output.GetText(), "Partitions").find ("There is no partition table.") != std::string::npos);
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }



    //  SiderReport.bin has the ROM in file order, the status page, each
    //  sector read and the sense of each failure.
    TEST_METHOD (BinaryFile_HasTheRomStatusSectorsAndSense)
    {
        static constexpr uint32_t  kTrack = 612 * 4 - 1;

        Rig                            rig;
        std::vector<SiderReportEntry>  entries;
        size_t                         sectors = 0;
        bool                           hasRom  = false;
        bool                           hasStat = false;
        bool                           hasSens = false;



        rig.apple.siderDisk = BuildDefaultDrive();
        rig.apple.siderRom.assign (SiderReport::kRomBytes, 0);
        rig.apple.siderRom[0]     = 0xC8;
        rig.apple.siderRom[0x700] = 0xC7;
        rig.apple.siderStatus[1]  = 0x9A;
        rig.apple.siderSense      = { 1, 2, 3, 4 };
        rig.apple.siderBadBlocks.insert (kTrack * 16);
        rig.Start();

        AssertSucceeded (rig.Run());

        entries = ReadEntries (rig.output);
        Assert::IsFalse (entries.empty());

        for (const SiderReportEntry & entry : entries)
        {
            if (entry.tag == SiderReport::kTagRom)
            {
                hasRom = true;
                Assert::AreEqual (0u, entry.number);
                Assert::IsTrue (entry.bytes == rig.apple.siderRom, L"the ROM in file order");
            }
            else if (entry.tag == SiderReport::kTagStatus)
            {
                hasStat = true;
                Assert::AreEqual (0u, entry.number);
                Assert::IsTrue (std::equal (entry.bytes.begin(), entry.bytes.end(), rig.apple.siderStatus.begin(), rig.apple.siderStatus.end()), L"the status page");
            }
            else if (entry.tag == SiderReport::kTagSense)
            {
                hasSens = true;
                Assert::AreEqual (kTrack * 32, entry.number, L"the sector that failed");
                Assert::IsTrue (entry.bytes.size() == 5 && entry.bytes[0] == 1 && entry.bytes[1] == 1 && entry.bytes[4] == 4, L"the sense bytes");
            }
            else
            {
                Assert::AreEqual (std::string (SiderReport::kTagSector), entry.tag);
                Assert::AreEqual ((size_t) 256, entry.bytes.size());
                Assert::IsTrue (std::equal (entry.bytes.begin(), entry.bytes.end(), rig.apple.siderDisk.begin() + (ptrdiff_t) ((size_t) entry.number * 256)),
                                std::format (L"sector {}", entry.number).c_str());
                sectors++;
            }
        }

        Assert::IsTrue (hasRom && hasStat && hasSens);
        Assert::IsTrue (sectors >= 2, L"sectors 0 and 1 at least");
        Assert::IsTrue (std::any_of (entries.begin(), entries.end(), [] (const SiderReportEntry & e) { return e.tag == SiderReport::kTagSector && e.number == 1; }), L"sector 1");
        Assert::AreEqual (0, rig.apple.writeRequests.load(), L"no writes");
    }
};
