#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Floppy35/LironCard.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DefaultCardsTests
//
//  The cards the shipped machines have: the ][+, the //e and the enhanced
//  //e have the UniDisk 3.5 interface card in slot 5 with no drive, and no
//  SCSI card. The ][ and the //c have neither card.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DefaultCardsTests)
{
public:

    TEST_METHOD (IIeHasAnEmptyUniDiskCard)
    {
        for (const char * id : { "Apple2e", "Apple2eEnhanced" })
        {
            TestMachine   machine (id);
            std::wstring  name = TextEncoding::NarrowToWide (id);



            Assert::IsTrue   (machine.GetRefs().scsiCards.empty(), name.c_str());
            Assert::AreEqual ((size_t) 1, machine.GetRefs().lironCards.size(), name.c_str());

            Assert::AreEqual ((size_t) 0, machine.GetRefs().lironCards[0]->GetDriveCount(), L"with no drive");
        }
    }


    TEST_METHOD (IIPlusHasAnEmptyUniDiskCard)
    {
        TestMachine  machine ("Apple2Plus");



        Assert::IsTrue   (machine.GetRefs().scsiCards.empty(), L"no SCSI card");
        Assert::AreEqual ((size_t) 1, machine.GetRefs().lironCards.size(), L"one UniDisk 3.5 interface card");
        Assert::AreEqual ((size_t) 0, machine.GetRefs().lironCards[0]->GetDriveCount(), L"with no drive");
    }


    TEST_METHOD (OtherMachinesHaveNeither)
    {
        for (const char * id : { "Apple2", "Apple2c" })
        {
            TestMachine   machine (id);
            std::wstring  name = TextEncoding::NarrowToWide (id);



            Assert::IsTrue (machine.GetRefs().scsiCards.empty(), name.c_str());
            Assert::IsTrue (machine.GetRefs().lironCards.empty(), name.c_str());
            Assert::IsNull (machine.GetRefs().apple2cSmartPort, name.c_str());
        }
    }


    //  A disk goes into a UniDisk 3.5 on the //e's slot 5 card while the
    //  machine runs, and comes out; a slot with no 3.5-inch drive fails.
    TEST_METHOD (Floppy35_InsertsAndEjectsLive)
    {
        FakeDiskFileIo          io;
        std::vector<Byte>       image (Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes, 0);
        MountDiagnosis          diagnosis;
        std::wstring            error;
        TestMachine::BlockCard  card { 5, kpszLironCardDevice, std::vector<PortConfig> (1) };



        card.ports[0].device = kpszUniDisk35Device;

        io.files["d.po"]  = image;
        io.stamps["d.po"] = FileStamp { image.size(), 1 };

        TestMachine  machine ("Apple2e", TestMachine::Slots::AsShipped, { card }, io);

        AssertSucceeded (machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, 5, 0, "d.po", diagnosis, error));
        Assert::IsTrue (machine.GetStorage().FindFloppy35 (5, 0)->HasDisk());

        AssertSucceeded (machine.GetStorage().EjectFloppy35 (5, 0));
        Assert::IsNull (machine.GetStorage().FindFloppy35 (4, 0));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, 4, 0, "d.po", diagnosis, error));
    }
};
