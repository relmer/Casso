#include "Pch.h"

#include "CassetteLinkRig.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassetteLinkTests
//
//  The link over the cassette ports of an emulated //e and ][+, in Casso's
//  audio encoding. Each test transfers a sector or two.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassetteLinkTests)
{
public:

    static constexpr Byte  kDataSector  = 6;
    static constexpr Byte  kBlankSector = 9;


    //  A sector's worth of bytes unlike any in the rig's disk.
    static std::vector<Byte>  MakePattern (Byte seed)
    {
        std::vector<Byte>  data (CassetteLinkRig::kSectorBytes);



        for (size_t i = 0; i < data.size(); i++)
        {
            data[i] = (Byte) (i * 3 + seed);
        }

        return data;
    }


    //  A sector with data, and one of zeros, read from a track.
    static void  ReadASector (const char * model, Byte track)
    {
        const Byte       sectors[] = { kDataSector, kBlankSector };
        CassetteLinkRig  rig (model, CassetteLinkRig::MakeDisk());



        Assert::IsTrue (rig.ReadSectors (track, sectors) == rig.GetImageSectors (track, sectors), rig.WideScreen().c_str());
    }


    //  A sector written, then the drive's disk compared with the image that
    //  was mounted: the sector has the bytes sent, and no other is changed.
    static void  WriteASector (const char * model, Byte track)
    {
        const Byte          sectors[] = { kDataSector };
        CassetteLinkRig     rig (model, CassetteLinkRig::MakeDisk());
        std::vector<Byte>   data      = MakePattern ((Byte) (track + 1));
        std::vector<Byte>   expected  = rig.disk;
        std::vector<Byte>   onDisk;
        SectorDecodeReport  report;



        std::copy (data.begin(), data.end(), expected.begin() + (ptrdiff_t) CassetteLinkRig::GetOffset (track, kDataSector));

        rig.WriteSectors (track, sectors, data);

        AssertSucceeded (Denibblizer::Denibblize (*rig.machine.GetDiskStore().GetImage (CassetteLinkRig::kDiskSlot, 0), DiskFormat::Dsk, onDisk, report));
        Assert::IsTrue (onDisk == expected, L"the drive's disk has the sector written, and no other");
    }


    TEST_METHOD (Sectors_AreReadOverTheCassettePorts_OfAnApple2e)      { ReadASector  ("Apple2e", 17); }
    TEST_METHOD (Sectors_AreReadOverTheCassettePorts_OfAnApple2Plus)   { ReadASector  ("Apple2Plus", 18); }
    TEST_METHOD (ASector_IsWritten_OnAnApple2Plus)                     { WriteASector ("Apple2Plus", 18); }
    TEST_METHOD (ASectorOfTheFirstTrack_IsWritten_OnAnApple2e)         { WriteASector ("Apple2e", 0); }
    TEST_METHOD (ASectorOfTheLastTrack_IsWritten_OnAnApple2e)          { WriteASector ("Apple2e", 34); }


    //  The audio both ways inverted, the PC's input at 48 kHz, weak, through
    //  a low-pass, with hiss and an offset.
    TEST_METHOD (ASector_IsRead_OverAPoorAudioPath)
    {
        static constexpr uint32_t  kRate  = 48000;
        static constexpr Byte      kTrack = 3;

        const Byte                     sectors[] = { kDataSector };
        CassetteLinkRig                rig ("Apple2e", CassetteLinkRig::MakeDisk());
        EmulatedCassetteAudio::Faults  faults;



        faults.invertToApple   = true;
        faults.invertFromApple = true;
        faults.level           = 0.03f;
        faults.hiss            = 0.004f;
        faults.lowPassHz       = 5000.0;
        faults.offset          = 0.01f;

        rig.Connect (faults, kRate);
        Assert::IsTrue (rig.ReadSectors (kTrack, sectors) == rig.GetImageSectors (kTrack, sectors), rig.WideScreen().c_str());
    }


    //  A program damaged on its way from the tape fails its CRC, and the host
    //  fails the operation rather than load the program over the cassette
    //  ports, which the cassette build doesn't take.
    TEST_METHOD (ADamagedProgram_FailsItsCrc_AndIsntLoadedAgain)
    {
        CassetteLinkRig           rig ("Apple2e", CassetteLinkRig::MakeDisk());
        const Byte                sectors[] = { 0 };
        std::vector<Byte>         program;
        std::string               errors;
        std::vector<Byte>         data;
        std::vector<std::string>  activity;
        CassoLinkStatus           status;
        Word                      last      = 0;
        ptrdiff_t                 reports   = 0;



        AssertSucceeded (LinkProgram::AssembleProgram (program, errors, LinkChip::Cassette));
        last = (Word) (LinkProgram::kProgramAddress + program.size() - 1);

        rig.host->SetActivitySink ([&activity] (const std::string & text) { activity.push_back (text); });
        rig.machine.GetCpu()->WriteByte (last, (Byte) (program.back() ^ 0x55));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CRC), rig.host->ReadSectors (1, 17, sectors, data, status));

        reports = std::count_if (activity.begin(), activity.end(), [] (const std::string & text) { return text.find ("failed its CRC check") != std::string::npos; });
        Assert::AreEqual<ptrdiff_t> (1, reports, L"the failed check is in the activity once");
    }
};
