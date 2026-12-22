#include "Pch.h"
#include "EhmTestHelper.h"
#include "GuestSession.h"
#include "MachineIdle.h"
#include "TestMachine.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestVisibleTwoImgTests
//
//  DOS 3.3 on a 2IMG image in a Disk II, for each payload format. DOS boots
//  from the image and saves a program to it. The image is then flushed,
//  mounted again and booted to catalog the program, and its header and comment
//  are compared with the ones it had before.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestVisibleTwoImgTests)
{
public:

    static constexpr int  kSlot  = 6;
    static constexpr int  kDrive = 0;

    static constexpr const char *  kImagePath = "master.2mg";


    static std::vector<Byte> MakeNibbles (const std::vector<Byte> & master)
    {
        DiskImage          image;
        std::vector<Byte>  nibbles;



        AssertSucceeded (Nibblizer::Nibblize (master, DiskFormat::Dsk, image));
        AssertSucceeded (NibbleImageCodec::Build (image, NibbleImageCodec::kNibTrackSize, nibbles));

        return nibbles;
    }


    //  The same disk with its sectors in the order a .po file has them.
    static std::vector<Byte> MakeProDosOrder (const std::vector<Byte> & master)
    {
        std::vector<Byte>  file;
        std::string        reason;



        AssertSucceeded (VolumeImage::Save (std::vector<Byte> (master.size(), 0), "master.po", master, file, reason));

        return file;
    }


    static void Boot (TestMachine & machine, const std::vector<Byte> & file)
    {
        MountDiagnosis            diagnosis;
        std::vector<std::string>  rows;



        machine.GetDiskStore().SetImageReader ([&file] (const std::string &, std::vector<Byte> & bytes) -> HRESULT
                                               {
                                                   bytes = file;
                                                   return S_OK;
                                               });

        machine.PowerCycle();

        AssertSucceeded (machine.GetDiskStore().Mount (kSlot, kDrive, kImagePath, diagnosis));

        GuestSession::StartFromPowerOn (machine);
        MachineIdle::RunUntilIdle (machine, 40'000'000ULL);

        Assert::IsTrue (GuestSession::TryPageToPrompt (machine, rows), L"DOS must boot to a prompt");
    }


    void VerifyBootAndSave (uint32_t format, const std::vector<Byte> & payload)
    {
        TestMachine               machine ("Apple2e");
        TwoImgHeader              header;
        TwoImgHeader              after;
        std::vector<Byte>         file;
        std::vector<Byte>         flushed;
        std::vector<Byte>         ignored;
        std::vector<std::string>  rows;
        std::string               error;



        header.format     = format;
        header.blockCount = (format == TwoImgHeader::kFormatProDosOrder) ? (uint32_t) (payload.size() / 512) : 0;
        header.comment    = "System Master";

        TwoImgContainer::Build (header, payload, file);

        machine.GetDiskStore().SetFlushSink ([&flushed] (const std::string &, const std::vector<Byte> & bytes) -> HRESULT
                                             {
                                                 flushed = bytes;
                                                 return S_OK;
                                             });

        Boot (machine, file);

        rows = GuestSession::TypeAndCollect (machine, "10 PRINT \"2IMG\"");
        rows = GuestSession::TypeAndCollect (machine, "SAVE BOXTEST");

        Assert::IsFalse (GuestSession::AnyRowContains (rows, "ERROR"), L"DOS must save without an error");

        AssertSucceeded (machine.GetDiskStore().GetFlusher().Flush (kSlot, kDrive));

        Assert::AreEqual (file.size(), flushed.size());
        Assert::IsTrue   (std::equal (file.begin(), file.begin() + TwoImgContainer::kHeaderSize, flushed.begin()), L"the header is the one the file had");
        AssertSucceeded  (TwoImgContainer::Parse (flushed, after, ignored, error));
        Assert::AreEqual (header.comment, after.comment);

        Boot (machine, flushed);

        rows = GuestSession::TypeAndCollect (machine, "CATALOG");

        Assert::IsTrue (GuestSession::AnyRowContains (rows, "BOXTEST"), L"DOS must catalog the program it saved");
    }


    TEST_METHOD (Dos33_DosOrder_BootsAndSaves)
    {
        VerifyBootAndSave (TwoImgHeader::kFormatDosOrder, GuestSession::RequireDos33Master());
    }


    TEST_METHOD (Dos33_ProDosOrder_BootsAndSaves)
    {
        VerifyBootAndSave (TwoImgHeader::kFormatProDosOrder, MakeProDosOrder (GuestSession::RequireDos33Master()));
    }


    TEST_METHOD (Dos33_Nibbles_BootsAndSaves)
    {
        VerifyBootAndSave (TwoImgHeader::kFormatNibbles, MakeNibbles (GuestSession::RequireDos33Master()));
    }
};
