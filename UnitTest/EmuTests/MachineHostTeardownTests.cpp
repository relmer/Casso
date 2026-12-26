#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "FluxTestImages.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Shell/MachineHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostTeardownTests
//
//  The order a host's parts are freed in.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineHostTeardownTests)
{
public:

    static constexpr int       kSlot        = 6;
    static constexpr int       kDrive       = 0;
    static constexpr Byte      kDiskFill    = 0xFF;
    static constexpr Byte      kWriteData   = 0xD5;
    static constexpr uint32_t  kWriteCycles = 400;



    //  Freed after the devices added before it.
    class Probe : public MemoryDevice
    {
    public:
        explicit Probe (std::function<void()> onFreed) : m_onFreed (std::move (onFreed)) {}
        ~Probe() override { m_onFreed(); }

        Byte  Read  (Word) override { return 0; }
        void  Write (Word, Byte) override {}
        Word  GetStart() const override { return 0; }
        Word  GetEnd() const override { return 0; }
        void  Reset() override {}

    private:
        std::function<void()>  m_onFreed;
    };



    //  A disk whose track 0 is flux.
    static vector<Byte>  MakeFluxWoz()
    {
        constexpr size_t           kTrackBits = 5120;
        const vector<Byte>         cells (kTrackBits / 8, kDiskFill);
        vector<WozSyntheticTrack>  tracks;
        vector<Byte>               woz;

        tracks.push_back ({ FluxTestImages::BitsToNominalFlux (cells, kTrackBits), 0, true, { 0 } });
        AssertSucceeded  (WozLoader::BuildSyntheticV21 (tracks, woz));

        return woz;
    }



    //  A drive ends its open write as it is freed, so the disk must be alive
    //  then. A write to a flux track makes the disk dirty only when it ends.
    TEST_METHOD (FreeingAHostDuringAWrite_EndsTheWriteBeforeTheDiskIsFreed)
    {
        auto                 host         = std::make_unique<MachineHost>();
        auto                 controller   = std::make_unique<Disk2Controller> (kSlot);
        auto                 storeAlive   = std::make_shared<bool> (true);
        auto                 storeLife    = std::weak_ptr<bool> (storeAlive);
        Disk2NibbleEngine  * engine       = &controller->GetDrive (kDrive).GetEngine();
        DiskImage          * image        = nullptr;
        bool                 wasDiskAlive = false;
        bool                 wasWritten   = false;

        host->GetRefs().diskController = controller.get();
        host->GetRefs().diskControllers.push_back (controller.get());

        host->GetDiskStore().SetFlushSink ([storeAlive] (const string &, const vector<Byte> &) { return S_OK; });
        storeAlive.reset();

        AssertSucceeded (host->GetDiskStore().MountFromBytes (kSlot, kDrive, "flux.woz", DiskFormat::Woz, MakeFluxWoz()));
        image = host->GetDiskStore().GetImage (kSlot, kDrive);

        engine->SetMotorOn   (true);
        engine->SetWriteMode (true);
        engine->WriteLatch   (kWriteData);
        engine->Tick         (kWriteCycles);

        Assert::IsTrue  (engine->IsOnFluxTrack());
        Assert::IsFalse (image->IsDirty(), L"the write is open");

        host->GetOwnedDevices().push_back (std::move (controller));
        host->GetOwnedDevices().push_back (std::make_unique<Probe> ([&]()
        {
            wasDiskAlive = !storeLife.expired();
            wasWritten   = wasDiskAlive && image->IsDirty();
        }));

        host.reset();

        Assert::IsTrue (wasDiskAlive, L"the disk must be freed after the drive");
        Assert::IsTrue (wasWritten,   L"the write must be in the disk when the drive is freed");
    }
};
