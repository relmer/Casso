#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "DiskSurface.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CrossFormatBootTests
//
//  A volume written to a ProDOS-ordered image and booted on an emulated //e.
//  CrossFormatWriteTests has the other checks of the images Casso writes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CrossFormatBootTests)
{
public:

    static constexpr const char *  kDos33Disk  = "Disks/Merlin-proDos2.23.dsk";

    //  Ceiling and sampling interval for the cold boot. Not run-until-idle:
    //  this disk boots into the assembler's own menu rather than to a prompt,
    //  so the idle rule never fires on it.
    static constexpr uint64_t  kBootCycles = 40'000'000ULL;
    static constexpr uint64_t  kBootSlice  =  2'000'000ULL;


    //  What the guest itself puts on screen once it has loaded off the image.
    //  Asserting on this rather than on "the screens matched" is what stops
    //  two identically blank machines from passing.
    static constexpr const char *  kMerlinMenuLine = "Catalog";


    //  Boots a mounted image, stopping as soon as `until` appears on screen.
    //  Returns the screen; `outCycles` is what it cost to get there, which is
    //  kBootCycles exactly when the guest never arrived.
    //
    //  Sliced rather than run flat out because a machine reading a mis-ordered
    //  disk executes whatever it loaded, and every illegal opcode it hits is a
    //  logged line -- measured at over a gigabyte for one 40-megacycle run.
    std::string BootAndScrape (const std::string  & name,
                               DiskFormat           format,
                               const vector<Byte> & bytes,
                               const std::string  & until,
                               uint64_t           & outCycles)
    {
        TestMachine   machine ("Apple2e");
        DiskImage    * img    = nullptr;
        std::string    joined;
        uint64_t       spent  = 0;


        machine.PowerCycle();

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, name, format, bytes),
            L"MountFromBytes must succeed");

        img = machine.GetDiskStore().GetImage (6, 0);
        Assert::IsNotNull (img, L"the mounted image must be present");

        GuestSession::StartFromPowerOn (machine);

        while (spent < kBootCycles && joined.find (until) == std::string::npos)
        {
            std::vector<std::string>  rows;

            machine.GetRunner().RunCycles (kBootSlice);
            spent += kBootSlice;

            rows   = TextScreenScraper::Scrape (machine);
            joined = "";

            for (const std::string & row : rows)
            {
                joined += row;
                joined += "\n";
            }
        }

        outCycles = spent;

        return joined;
    }

    TEST_METHOD (AVolumeWrittenAsPo_BootsToTheSameScreenAsTheVolumeItCameFrom)
    {
        // The guest-visible half. A real 6502 runs the boot ROM and then DOS's
        // own RWTS against the ProDOS-ordered image this code wrote; the same
        // volume as a DOS-ordered image is the control. A reorder that is wrong
        // but self-consistent puts every sector at the wrong physical address,
        // and the machine simply does not get where it was going.
        //
        // The control screen is required to carry real content, because two
        // blank screens compare equal and would prove nothing at all.
        vector<Byte>  sectors;
        vector<Byte>  po;
        std::string   reason;
        std::string   fromDsk;
        std::string   fromPo;
        uint64_t      dskCycles = 0;
        uint64_t      poCycles  = 0;

        AssertSucceeded (FixtureProvider().OpenFixture (kDos33Disk, sectors));
        AssertSucceeded (VolumeImage::Save (sectors, "merlin.po", sectors, po, reason));

        // Checked before either machine is started. It is the same claim this
        // test makes, stated cheaply, and putting it first means a mis-ordered
        // image fails here in milliseconds rather than by running a 6502
        // through forty megacycles of whatever it managed to load.
        DiskSurface::AssertSame (sectors, po);

        fromDsk = BootAndScrape ("merlin.dsk", DiskFormat::Dsk, sectors, kMerlinMenuLine, dskCycles);

        Assert::IsTrue (fromDsk.find (kMerlinMenuLine) != std::string::npos,
            L"the control boot must actually load the assembler off the disk and show its "
            L"menu -- two blank screens would compare equal and prove nothing");

        fromPo = BootAndScrape ("merlin.po", DiskFormat::Po, po, kMerlinMenuLine, poCycles);

        Assert::IsTrue (fromPo.find (kMerlinMenuLine) != std::string::npos,
            L"and the ProDOS-ordered image this code wrote must get the guest to the same "
            L"place: a wrong reorder puts every sector at the wrong physical address and "
            L"the machine never arrives");

        Assert::AreEqual (fromDsk, fromPo, L"screen for screen");
        Assert::AreEqual (dskCycles, poCycles);
    }
};
