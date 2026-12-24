#include "Pch.h"

#include "Apple3Tests/Apple3TestFixture.h"
#include "Core/TextEncoding.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/Events/Apple3IoLabels.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple3/Apple3CharacterSet.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Machines/Apple3/Apple3Sound.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineClockPanel.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/Panes/MemoryMapBar.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3PanelTests
//
//  The Apple /// panels as a machine lists them, and the data the graphic
//  panels draw: the banked memory map, the character set, the DAC trace and
//  the four drive heads, and the labels of the Apple /// I/O addresses.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3PanelTests)
{
public:

    static DiagnosticsSnapshot Snapshot (const IDiagnosticsProvider & provider)
    {
        DiagnosticsSnapshot  snapshot;



        provider.GetDiagnostics (snapshot);
        return snapshot;
    }


    TEST_METHOD (EachPanelId_HasAProviderWithGroups)
    {
        auto                                       bus       = std::make_unique<MemoryBus>();   // heap: the page tables overflow the frame (C6262)
        auto                                       system    = std::make_unique<Apple3System> (*bus);
        std::vector<const IDiagnosticsProvider *>  providers;
        const std::vector<std::string>             panelIds  =
        {
            "apple3.memory", "apple3.via.d", "apple3.via.e", "apple3.video", "apple3.charset", "apple3.keyboard",
            "apple3.disk",   "apple3.sound", "apple3.clock", "apple3.serial", "apple3.joystick", "apple3.slots",
        };



        system->GetDiagnosticsProviders (providers);

        for (const std::string & id : panelIds)
        {
            const IDiagnosticsProvider * found = nullptr;

            for (const IDiagnosticsProvider * provider : providers)
            {
                found = (provider->GetDiagnosticsId() == id) ? provider : found;
            }

            Assert::IsNotNull (found, TextEncoding::NarrowToWide (id).c_str());
            Assert::IsFalse (found->GetDiagnosticsTitle().empty(), TextEncoding::NarrowToWide (id).c_str());
            Assert::IsFalse (Snapshot (*found).groups.empty(), TextEncoding::NarrowToWide (id).c_str());
        }
    }


    TEST_METHOD (AnApple2Machine_ListsNoApple3Panel)
    {
        TestMachine  machine ("Apple2e");



        for (const IDiagnosticsProvider * provider : machine.GetClockPanel().GetProviders())
        {
            Assert::IsTrue (provider->GetDiagnosticsId().rfind ("apple3.", 0) != 0, L"no Apple /// panel on an Apple II");
        }
    }


    TEST_METHOD (MemoryMap_ListsBanksIoAndProtectedRam)
    {
        Apple3TestFixture             f;
        DiagnosticsSnapshot           snapshot;
        const DiagnosticsMemoryMap  * map      = nullptr;



        f.mmu.SetEnvironment (0x7C);
        f.mmu.SetBank        (0);

        snapshot = Snapshot (f.mmu);
        map      = std::get_if<DiagnosticsMemoryMap> (&snapshot.visual);

        Assert::IsNotNull (map);
        Assert::IsTrue (map->isBanked);
        Assert::IsTrue (map->pages[0xC0].read == MemorySource::Io,  L"$C000 is I/O");
        Assert::IsTrue (map->pages[0xFF].read == MemorySource::SystemBank, L"$FF00 is the system bank with the ROM not selected");
        Assert::AreEqual ((int) MemorySource::Bank, (int) map->pages[0x40].read, L"$4000 is a numbered bank");
        Assert::AreEqual ((Byte) 0, map->pages[0x40].readBank);
        Assert::IsTrue (map->pages[0x01].read == MemorySource::SystemBank, L"$0100 is the system bank");
        Assert::IsTrue (map->pages[0xD0].write == MemorySource::ProtectedRam, L"$D000 writes are ignored");
    }


    TEST_METHOD (CharacterSet_PublishesAllGlyphs)
    {
        Apple3CharacterSet               characters;
        DiagnosticsSnapshot              snapshot   = Snapshot (characters);
        const DiagnosticsCharacterSet  * set        = std::get_if<DiagnosticsCharacterSet> (&snapshot.visual);



        Assert::IsNotNull (set);
        Assert::AreEqual<size_t> (DiagnosticsCharacterSet::kGlyphCount * DiagnosticsCharacterSet::kRowCount, set->rows.size());
    }


    TEST_METHOD (DacTrace_RecordsLevelChangesOnly)
    {
        Apple3Sound                 sound;
        uint64_t                    ticks  = 0;
        DiagnosticsSnapshot         snapshot;
        const DiagnosticsDacTrace * trace  = nullptr;



        sound.SetTickSource (&ticks, 1000000.0);
        sound.SetDacPort    (0x10);
        sound.SetDacPort    (0x10);
        sound.SetDacPort    (0x20);

        snapshot = Snapshot (sound);
        trace    = std::get_if<DiagnosticsDacTrace> (&snapshot.visual);

        Assert::IsNotNull (trace);
        Assert::AreEqual ((Byte) 0x20, trace->value);
        Assert::AreEqual<size_t> (2, trace->recent.size());
        Assert::AreEqual ((Byte) 0x10, trace->recent.front());
    }


    TEST_METHOD (DiskPanel_PublishesFourDriveHeads)
    {
        auto                         bus      = std::make_unique<MemoryBus>();   // heap: the page tables overflow the frame (C6262)
        auto                         system   = std::make_unique<Apple3System> (*bus);
        DiagnosticsSnapshot          snapshot = Snapshot (system->GetDiskController());
        const DiagnosticsDiskHead  * head     = std::get_if<DiagnosticsDiskHead> (&snapshot.visual);



        Assert::IsNotNull (head);
        Assert::AreEqual (4, head->driveCount);
        Assert::AreEqual<size_t> (4, head->quarterTracks.size());
    }


    TEST_METHOD (IoLabels_NameTheApple3Functions)
    {
        Assert::AreEqual (std::string ("Keyboard KA port"),       Apple3IoLabels::GetLabel (0xC000));
        Assert::AreEqual (std::string ("Keyboard KB port"),       Apple3IoLabels::GetLabel (0xC008));
        Assert::AreEqual (std::string ("Clear keyboard strobe"),  Apple3IoLabels::GetLabel (0xC010));
        Assert::AreEqual (std::string ("Speaker toggle"),         Apple3IoLabels::GetLabel (0xC030));
        Assert::AreEqual (std::string ("Joystick port A switch 0"), Apple3IoLabels::GetLabel (0xC061));
        Assert::AreEqual (std::string ("A/D timeout"),            Apple3IoLabels::GetLabel (0xC066));
        Assert::AreEqual (std::string ("Internal drive motor select"), Apple3IoLabels::GetLabel (0xC0D4));
        Assert::AreEqual (std::string ("Disk motors on"),         Apple3IoLabels::GetLabel (0xC0E9));
        Assert::AreEqual (std::string ("6551 status"),            Apple3IoLabels::GetLabel (0xC0F1));
        Assert::AreEqual (std::string ("D VIA port B: zero page register"), Apple3IoLabels::GetLabel (0xFFD0));
        Assert::AreEqual (std::string ("E VIA port A: bank register"),      Apple3IoLabels::GetLabel (0xFFE1));
        Assert::IsTrue   (Apple3IoLabels::GetLabel (0x1234).empty());
    }


    TEST_METHOD (Legend_ListsTheBankedMapEntries)
    {
        Assert::IsFalse (ColorLegend::GetEntriesFor (ColorLegend::Pane::BankedMemoryMap).empty());
    }
};
