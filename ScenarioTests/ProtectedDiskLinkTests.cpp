#include "Pch.h"

#include "CaptureBootHelper.h"
#include "EhmTestHelper.h"
#include "CassoLink/VirtualTimeRig.h"
#include "CassoLink/Session/RawWritePass.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "DiskCheck/BootCheck.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProtectedDiskLinkScenarioTests
//
//  A copy-protected disk copied over the link as Casso Explorer copies one:
//  captured raw into a WOZ, and the WOZ written raw to a blank disk in the
//  same drive. The copy boots, as the disk does. The images are in the game
//  images.
//
//  The link is a serial cable to a //c, a //c Plus, or a //e, or an Uthernet II
//  in a //e. Serial and Ethernet have different builds of the program and its
//  modules. A //c Plus is the one Apple whose speed depends on how long ago it
//  accessed a drive.
//
//  Three disks are written from their images on some Apples, with no capture:
//  Choplifter, whose spiral loses data between tracks 21.5 and 22 when a
//  capture of it is written, and Karateka and Lode Runner on a //e. A Disk II
//  card's latch has a sync byte for less time than a //c's does, and a capture
//  on a //e can get the length of a few of their tracks wrong. Bandits isn't
//  here: its protection is in the bit rate, which a Disk II can't write.
//
//  Whole disks take too long unoptimized, so the copies are in Release only,
//  and the longer ones are on demand. With CASSO_PROTECTED_OUT set to a folder,
//  each capture, its reads, and its copy are saved there.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProtectedDiskLinkScenarioTests)
{
public:

    using Medium = VirtualTimeRig::Medium;

    static constexpr const char *  kCapture     = "C:\\Box\\capture.woz";
    static constexpr const char *  kReads       = "C:\\Box\\capture.reads";
    static constexpr const char *  kIIc         = "Apple2c";
    static constexpr const char *  kIIcPlus     = "Apple2cPlus";
    static constexpr const char *  kIIeEnhanced = "Apple2eEnhanced";
    static constexpr uint64_t      kCopyMs      = 60 * 60 * 1000;
    static constexpr size_t        kBlocks800K  = 1600;


    static BootVerdict  Boot (const std::vector<Byte> & woz)
    {
        BootReport                report;
        std::string               machine;
        std::vector<std::string>  missing;



        AssertSucceeded (BootCheck::Run (woz, DiskFormat::Woz, "Apple //e enhanced", {}, CaptureBootHelper::BuildFromFixtures, report, machine, missing));
        Logger::WriteMessage (std::format ("Boot {}: {}\n", BootProbe::GetVerdictName (report.verdict), report.reason).c_str());

        return report.verdict;
    }


    static void  AssertDone (VirtualTimeRig & rig, const std::shared_ptr<LinkOperation> & operation, const std::wstring & what)
    {
        uint64_t  started = rig.line.GetTickMs();
        bool      isDone  = rig.line.RunUntil ([&rig, operation] () { return rig.IsDone (operation); }, kCopyMs);



        Assert::IsTrue (isDone, (what + L": ends" + TextEncoding::NarrowToWide (rig.Describe (0))).c_str());
        AssertSucceeded (operation->result, (what + L": " + TextEncoding::NarrowToWide (operation->message + rig.Describe (0))).c_str());

        Logger::WriteMessage (std::format ("{}: {:.0f} s of the Apple's time\n", TextEncoding::WideToUtf8 (what), (double) (rig.line.GetTickMs() - started) / 1000.0).c_str());
    }


    //  The marker lines of the activity log end in the position, so each is
    //  matched by its start.
    static size_t  CountMissedMarkers (const VirtualTimeRig & rig)
    {
        std::string  line  = "* " + RawWritePass::DescribeMarkerMissed (0);
        size_t       count = 0;



        for (int position = 0; position < DiskImage::kQuarterTrackCount; position++)
        {
            line   = "* " + RawWritePass::DescribeMarkerMissed (position);
            count += (size_t) std::ranges::count (rig.sink.lines, line);
        }

        return count;
    }


    //  A WOZ with no tracks. The emulated drive writes one at 300 rpm, and a
    //  sector image's tracks are shorter, as if the drive were 0.8% fast: too
    //  short for a disk that fills its tracks.
    static std::vector<Byte>  MakeUnformatted()
    {
        DiskImage          image;
        std::vector<Byte>  woz;



        AssertSucceeded (WozLoader::Serialize (image, woz));
        return woz;
    }


    static void  Save (const std::wstring & name, const std::vector<Byte> & bytes)
    {
        wchar_t  folder[MAX_PATH] = {};



        if (GetEnvironmentVariableW (L"CASSO_PROTECTED_OUT", folder, MAX_PATH) != 0)
        {
            std::ofstream (std::filesystem::path (folder) / name, std::ios::binary).write (reinterpret_cast<const char *> (bytes.data()), (std::streamsize) bytes.size());
        }
    }


    static void  LogActivity (const VirtualTimeRig & rig)
    {
        for (const std::string & line : rig.sink.lines)
        {
            if (line.starts_with ("* "))
            {
                Logger::WriteMessage ((line + "\n").c_str());
            }
        }
    }


    static void  AssertCopied (const wchar_t * name, const char * machineId, Medium medium, bool isCaptured = true)
    {
        std::vector<Byte>        source  = CaptureBootHelper::RequireGame (name);
        std::vector<Byte>        blank (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>        copy;
        VirtualTimeRig::Options  options;
        std::wstring             what    = std::format (L"{} on {} over {}", name, TextEncoding::NarrowToWide (machineId), medium == Medium::Network ? L"Ethernet" : L"serial");
        size_t                   missed  = 0;



        options.machineId = machineId;
        options.disk      = blank;
        options.medium    = medium;

        //  A //c Plus boots its internal 3.5-inch drive, and has a Disk IIc
        //  beside it.
        if (options.machineId == kIIcPlus)
        {
            options.volumes.push_back (VirtualTimeRig::MakeVolume ("INTERNAL", kBlocks800K));
        }

        VirtualTimeRig  rig (options);

        Assert::IsTrue (rig.isReady, (what + L": the link is ready").c_str());

        rig.sink.savingReads = true;
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (VirtualTimeRig::kDiskSlot, 0, "", DiskFormat::Woz, source));

        if (!isCaptured)
        {
            rig.fileIo.files[kCapture]  = source;
            rig.fileIo.stamps[kCapture] = FileStamp { source.size(), 1 };
        }
        else
        {
            AssertDone (rig, rig.session->CaptureDisk (1, kCapture), what + L", captured");
            Save (std::format (L"{} {} {}.reads", name, TextEncoding::NarrowToWide (machineId), (int) medium), rig.fileIo.files.at (kReads));
        }

        Assert::IsTrue (rig.fileIo.files.contains (kCapture), (what + L": the capture is saved").c_str());

        //  A raw write's waits are counted in cycles, so the drive turns at the
        //  nominal cell. A capture has the drive's drift, which spreads its
        //  reads over the time a byte is in the latch.
        rig.machine.GetRefs().diskController->SetDriveLag (false);
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (VirtualTimeRig::kDiskSlot, 0, "", DiskFormat::Woz, MakeUnformatted()));
        AssertDone (rig, rig.session->WriteDisk (1, kCapture), what + L", written");

        missed = CountMissedMarkers (rig);
        Logger::WriteMessage (std::format ("{} markers missed\n", missed).c_str());

        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (VirtualTimeRig::kDiskSlot, 0), copy));

        LogActivity (rig);
        Save (std::format (L"{} {} {} capture.woz", name, TextEncoding::NarrowToWide (machineId), (int) medium), rig.fileIo.files.at (kCapture));
        Save (std::format (L"{} {} {} copy.woz",    name, TextEncoding::NarrowToWide (machineId), (int) medium), copy);

        Assert::IsTrue   (Boot (source) == BootVerdict::Booted,                       (what + L": the disk boots").c_str());
        Assert::IsTrue   (Boot (rig.fileIo.files.at (kCapture)) == BootVerdict::Booted, (what + L": the capture boots").c_str());
        Assert::IsTrue   (Boot (copy) == BootVerdict::Booted,                         (what + L": the copy boots").c_str());
        Assert::AreEqual ((size_t) 0, missed,                                         (what + L": every marker is found").c_str());
    }


#ifdef NDEBUG

    TEST_METHOD (HardHatMack_IsCopied_OnAnApple2c_OverSerial)     { AssertCopied (L"HardHatMack.woz", kIIc, Medium::Serial); }
    TEST_METHOD (HardHatMack_IsCopied_OnAnApple2cPlus_OverSerial) { AssertCopied (L"HardHatMack.woz", kIIcPlus, Medium::Serial); }
    TEST_METHOD (HardHatMack_IsCopied_OnAnApple2e_OverSerial)     { AssertCopied (L"HardHatMack.woz", kIIeEnhanced, Medium::Serial); }
    TEST_METHOD (HardHatMack_IsCopied_OnAnApple2e_OverEthernet)   { AssertCopied (L"HardHatMack.woz", kIIeEnhanced, Medium::Network); }

    TEST_METHOD (Choplifter_IsWritten_OnAnApple2cPlus_OverSerial) { AssertCopied (L"Choplifter.woz", kIIcPlus, Medium::Serial, false); }
    TEST_METHOD (Choplifter_IsWritten_OnAnApple2e_OverEthernet)   { AssertCopied (L"Choplifter.woz", kIIeEnhanced, Medium::Network, false); }
    TEST_METHOD (Karateka_IsWritten_OnAnApple2cPlus_OverSerial)   { AssertCopied (L"Karateka.woz", kIIcPlus, Medium::Serial, false); }
    TEST_METHOD (Karateka_IsWritten_OnAnApple2e_OverEthernet)     { AssertCopied (L"Karateka.woz", kIIeEnhanced, Medium::Network, false); }
    TEST_METHOD (LodeRunner_IsWritten_OnAnApple2cPlus_OverSerial) { AssertCopied (L"LodeRunner.woz", kIIcPlus, Medium::Serial, false); }
    TEST_METHOD (LodeRunner_IsWritten_OnAnApple2e_OverEthernet)   { AssertCopied (L"LodeRunner.woz", kIIeEnhanced, Medium::Network, false); }

    TEST_METHOD (OnDemand_AppleStellarInvaders_IsCopied_OnAnApple2c_OverSerial)     { AssertCopied (L"AppleStellarInvaders.woz", kIIc, Medium::Serial); }
    TEST_METHOD (OnDemand_AppleStellarInvaders_IsCopied_OnAnApple2cPlus_OverSerial) { AssertCopied (L"AppleStellarInvaders.woz", kIIcPlus, Medium::Serial); }
    TEST_METHOD (OnDemand_AppleStellarInvaders_IsCopied_OnAnApple2e_OverSerial)     { AssertCopied (L"AppleStellarInvaders.woz", kIIeEnhanced, Medium::Serial); }
    TEST_METHOD (OnDemand_AppleStellarInvaders_IsCopied_OnAnApple2e_OverEthernet)   { AssertCopied (L"AppleStellarInvaders.woz", kIIeEnhanced, Medium::Network); }
    TEST_METHOD (OnDemand_Archon_IsCopied_OnAnApple2c_OverSerial)                   { AssertCopied (L"Archon.woz", kIIc, Medium::Serial); }
    TEST_METHOD (OnDemand_Archon_IsCopied_OnAnApple2cPlus_OverSerial)               { AssertCopied (L"Archon.woz", kIIcPlus, Medium::Serial); }
    TEST_METHOD (OnDemand_Archon_IsCopied_OnAnApple2e_OverSerial)                   { AssertCopied (L"Archon.woz", kIIeEnhanced, Medium::Serial); }
    TEST_METHOD (OnDemand_Archon_IsCopied_OnAnApple2e_OverEthernet)                 { AssertCopied (L"Archon.woz", kIIeEnhanced, Medium::Network); }
    TEST_METHOD (OnDemand_RockysBoots_IsCopied_OnAnApple2c_OverSerial)              { AssertCopied (L"RockysBoots.woz", kIIc, Medium::Serial); }
    TEST_METHOD (OnDemand_RockysBoots_IsCopied_OnAnApple2cPlus_OverSerial)          { AssertCopied (L"RockysBoots.woz", kIIcPlus, Medium::Serial); }
    TEST_METHOD (OnDemand_RockysBoots_IsCopied_OnAnApple2e_OverSerial)              { AssertCopied (L"RockysBoots.woz", kIIeEnhanced, Medium::Serial); }
    TEST_METHOD (OnDemand_RockysBoots_IsCopied_OnAnApple2e_OverEthernet)            { AssertCopied (L"RockysBoots.woz", kIIeEnhanced, Medium::Network); }

    TEST_METHOD (OnDemand_Karateka_IsCopied_OnAnApple2c_OverSerial)       { AssertCopied (L"Karateka.woz", kIIc, Medium::Serial); }
    TEST_METHOD (OnDemand_Karateka_IsCopied_OnAnApple2cPlus_OverSerial)   { AssertCopied (L"Karateka.woz", kIIcPlus, Medium::Serial); }
    TEST_METHOD (OnDemand_LodeRunner_IsCopied_OnAnApple2c_OverSerial)     { AssertCopied (L"LodeRunner.woz", kIIc, Medium::Serial); }
    TEST_METHOD (OnDemand_LodeRunner_IsCopied_OnAnApple2cPlus_OverSerial) { AssertCopied (L"LodeRunner.woz", kIIcPlus, Medium::Serial); }
#endif
};
