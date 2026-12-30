#include "Pch.h"

#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Debugger/Panes/MemoryPane.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryRegionOutlineTests
//
//  The regions a memory window outlines: ROM, I/O, the language card's banks
//  and aux RAM each a region of its own, every slot's ROM apart from the
//  next, each labeled and colored as its bytes or the memory map are, and
//  main RAM in none. The window turns the hex view's outlines on.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (MemoryRegionOutlineTests)
    {
    public:

        static constexpr int  kPage = 256;


        static void  Show (MemoryEditModel & model, Word first, std::initializer_list<MemoryRegion> pages)
        {
            std::vector<std::optional<Byte>>  bytes;
            std::vector<MemoryRegion>         regions;

            for (MemoryRegion region : pages)
            {
                for (int i = 0; i < kPage; i++)
                {
                    bytes.push_back (region == MemoryRegion::Io ? std::optional<Byte>() : std::optional<Byte> ((Byte) i));
                    regions.push_back (region);
                }
            }

            model.SetContents (first, bytes, regions);
        }


        static uint16_t  ReadRegion (const MemoryEditModel & model, Word address)
        {
            uint16_t  region = 0xFFFF;

            model.ReadRegions (address, std::span<uint16_t> (&region, 1));
            return region;
        }


        TEST_METHOD (EachSlotsRomIsARegionOfItsOwn)
        {
            uint16_t  slot5 = MemoryEditModel::GetRegionKey (MemoryRegion::SlotRom, 0xC500);
            uint16_t  slot6 = MemoryEditModel::GetRegionKey (MemoryRegion::SlotRom, 0xC6FF);



            Assert::AreNotEqual (slot5, slot6);
            Assert::AreEqual    (std::wstring (L"Slot 5: empty"), MemoryEditModel::GetRegionLabel (slot5));
            Assert::AreEqual    (std::wstring (L"Slot 6: empty"), MemoryEditModel::GetRegionLabel (slot6));
            Assert::AreEqual    (std::wstring (L"Expansion ROM"), MemoryEditModel::GetRegionLabel (MemoryEditModel::GetRegionKey (MemoryRegion::SlotRom, 0xC800)));
        }


        TEST_METHOD (EveryOtherRegionHasItsLabelAndMainRamHasNone)
        {
            Assert::AreEqual (std::wstring (L"ROM"),       MemoryEditModel::GetRegionLabel (MemoryEditModel::GetRegionKey (MemoryRegion::Rom,     0xF800)));
            Assert::AreEqual (std::wstring (L"I/O"),       MemoryEditModel::GetRegionLabel (MemoryEditModel::GetRegionKey (MemoryRegion::Io,      0xC000)));
            Assert::AreEqual (std::wstring (L"LC bank 1"), MemoryEditModel::GetRegionLabel (MemoryEditModel::GetRegionKey (MemoryRegion::LcBank1, 0xD000)));
            Assert::AreEqual (std::wstring (L"LC bank 2"), MemoryEditModel::GetRegionLabel (MemoryEditModel::GetRegionKey (MemoryRegion::LcBank2, 0xD000)));
            Assert::AreEqual (std::wstring (L"Aux RAM"),   MemoryEditModel::GetRegionLabel (MemoryEditModel::GetRegionKey (MemoryRegion::AuxRam,  0x0400)));
            Assert::AreEqual ((uint16_t) 0,                MemoryEditModel::GetRegionKey (MemoryRegion::MainRam, 0x0400));
        }


        TEST_METHOD (TheShownBytesGiveTheirRegionsAndUnreadOnesUnknown)
        {
            MemoryEditModel  model;



            Show (model, 0xC000, { MemoryRegion::Io, MemoryRegion::SlotRom });

            Assert::AreEqual (MemoryEditModel::kRegionIo, ReadRegion (model, 0xC07F));
            Assert::AreEqual ((uint16_t) (MemoryEditModel::kRegionSlotIo + 7), ReadRegion (model, 0xC0FF), L"slot 7's I/O is a separate range");
            Assert::AreEqual (MemoryEditModel::GetRegionKey (MemoryRegion::SlotRom, 0xC100), ReadRegion (model, 0xC100));
            Assert::AreEqual (IDxuiHexSource::kRegionUnknown, ReadRegion (model, 0x0300), L"a byte the window never read has an unknown region");
        }


        //  A slot's ROM page and its I/O are labeled with the card in it; an
        //  empty slot's with its number, and slot 0's I/O is the language
        //  card's.
        TEST_METHOD (ASlotsRangesAreLabeledWithItsCard)
        {
            MemoryRegionKeys::SlotCards  cards;



            cards[1] = "Parallel printer";
            cards[2] = "Super Serial Card";

            Assert::AreEqual (std::wstring (L"Slot 2: Super Serial Card"),   MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::SlotRom, 0xC200), cards));
            Assert::AreEqual (std::wstring (L"Slot 2: Super Serial Card"),   MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC0AF), cards));
            Assert::AreEqual (std::wstring (L"Slot 1: parallel printer"),    MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::SlotRom, 0xC100), cards), L"a common noun in sentence case");
            Assert::AreEqual (std::wstring (L"Slot 4: empty"),               MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::SlotRom, 0xC400), cards));
            Assert::AreEqual (std::wstring (L"Slot 4: empty"),               MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC0C0), cards));
            Assert::AreEqual (std::wstring (L"Slot 0: language card switches"), MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC080), cards));
            Assert::AreEqual (std::wstring (L"I/O"),                         MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC07F), cards));
            Assert::IsTrue   (MemoryRegionKeys::IsIo  (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC0AF)), L"a slot's I/O is drawn as I/O");
            Assert::IsTrue   (MemoryRegionKeys::IsRom (MemoryRegionKeys::GetKey (MemoryRegion::SlotRom, 0xC200)), L"a slot's page as ROM");
        }


        //  A ROM byte's label has the part of the ROM, by the machine; a slot's
        //  ROM page has the card in the slot.
        TEST_METHOD (ARomLabelGivesThePart)
        {
            MemoryRegionKeys::SlotCards  cards;
            std::string                  machine = "Apple2eEnhanced";



            cards[6] = "Disk ][";

            Assert::AreEqual (std::wstring (L"Monitor"),            MemoryRegionKeys::GetRomArea ("Apple2Plus",      0xFDED));
            Assert::AreEqual (std::wstring (L"Applesoft BASIC"),    MemoryRegionKeys::GetRomArea ("Apple2e",         0xD000));
            Assert::AreEqual (std::wstring (L"Integer BASIC"),      MemoryRegionKeys::GetRomArea ("Apple2",          0xE000));
            Assert::IsTrue   (MemoryRegionKeys::GetRomArea ("Apple2", 0xD000).empty(), L"no part of the original ROM there");
            Assert::AreEqual (std::wstring (L"80-column firmware"), MemoryRegionKeys::GetRomArea ("Apple2eEnhanced", 0xC300));
            Assert::AreEqual (std::wstring (L"80-column firmware"), MemoryRegionKeys::GetRomArea ("Apple2eEnhanced", 0xC800));
            Assert::AreEqual (std::wstring (L"internal firmware"),  MemoryRegionKeys::GetRomArea ("Apple2c",         0xC800));

            Assert::AreEqual (std::wstring (L"ROM: Applesoft BASIC"),
                              MemoryRegionKeys::GetRomLabel (MemoryRegionKeys::kRegionRom, 0xE000, cards, machine));
            Assert::AreEqual (std::wstring (L"Slot 6: Disk ]["),
                              MemoryRegionKeys::GetRomLabel (MemoryRegionKeys::GetKey (MemoryRegion::SlotRom, 0xC600), 0xC600, cards, machine));
            Assert::AreEqual (std::wstring (L"LC bank 2"),
                              MemoryRegionKeys::GetRomLabel (MemoryRegionKeys::kRegionLcBank2, 0xD000, cards, machine), L"no ROM behind it");
            Assert::AreEqual (std::wstring (L"ROM: Applesoft BASIC, Monitor"),
                              MemoryRegionKeys::GetRangeLabel (MemoryRegionKeys::kRegionRom, 0xD000, 0x3000, cards, machine), L"a range's parts, each once");
        }


        //  A section's soft switches by the machine: the //e's 80STORE and
        //  ALTZP, the language card's switches where there is a language
        //  card, and none for main RAM no switch selects.
        TEST_METHOD (ASectionGivesItsSoftSwitches)
        {
            MemoryRegionKeys::SlotCards  cards;
            MemoryRegionKeys::SlotCards  withLc;



            withLc[0] = "Language Card";

            Assert::AreEqual (std::wstring (L"HIRES, PAGE2, 80STORE"), MemoryRegionKeys::GetSwitches (0, 0x2000, cards, "Apple2eEnhanced"));
            Assert::AreEqual (std::wstring (L"HIRES, PAGE2"),          MemoryRegionKeys::GetSwitches (0, 0x2000, cards, "Apple2Plus"));
            Assert::AreEqual (std::wstring (L"TEXT, PAGE2"),           MemoryRegionKeys::GetSwitches (0, 0x0800, cards, "Apple2c"));
            Assert::AreEqual (std::wstring (L"ALTZP"),                 MemoryRegionKeys::GetSwitches (0, 0x0100, cards, "Apple2c"));
            Assert::IsTrue   (MemoryRegionKeys::GetSwitches (0, 0x0100, cards, "Apple2Plus").empty(), L"no ALTZP before the //e");
            Assert::IsTrue   (MemoryRegionKeys::GetSwitches (0, 0x6000, cards, "Apple2eEnhanced").empty(), L"no switch selects main RAM");

            Assert::AreEqual (std::wstring (L"$C080-$C08F"), MemoryRegionKeys::GetSwitches (MemoryRegionKeys::kRegionLcBank2, 0xD000, cards,  "Apple2e"));
            Assert::AreEqual (std::wstring (L"$C080-$C08F"), MemoryRegionKeys::GetSwitches (MemoryRegionKeys::kRegionRom,     0xD000, withLc, "Apple2Plus"));
            Assert::IsTrue   (MemoryRegionKeys::GetSwitches (MemoryRegionKeys::kRegionRom, 0xD000, cards, "Apple2Plus").empty(), L"no language card");

            Assert::AreEqual (std::wstring (L"SLOTC3ROM, INTCXROM"), MemoryRegionKeys::GetSwitches (MemoryRegionKeys::GetKey (MemoryRegion::SlotRom, 0xC300), 0xC300, cards, "Apple2eEnhanced"));
            Assert::AreEqual (std::wstring (L"INTCXROM"),            MemoryRegionKeys::GetSwitches (MemoryRegionKeys::kRegionExpansionRom,                0xC800, cards, "Apple2eEnhanced"));
            Assert::IsTrue   (MemoryRegionKeys::GetSwitches (MemoryRegionKeys::kRegionIo, 0xC000, cards, "Apple2eEnhanced").empty(), L"no switch selects the I/O");
        }


        TEST_METHOD (AnApple3sSectionsGiveItsRegisters)
        {
            MemoryRegionKeys::SlotCards  cards;



            Assert::AreEqual (std::wstring (L"$FFD0"), MemoryRegionKeys::GetSwitches (0, 0x0100, cards, "Apple3"));
            Assert::AreEqual (std::wstring (L"PAGE2"), MemoryRegionKeys::GetSwitches (0, 0x0800, cards, "Apple3"));
            Assert::AreEqual (std::wstring (L"$FFEF"), MemoryRegionKeys::GetSwitches (0, 0x6000, cards, "Apple3Plus"));
            Assert::IsTrue   (MemoryRegionKeys::GetSwitches (0, 0xA000, cards, "Apple3").empty(), L"$A000 is always the system bank");

            Assert::AreEqual (std::wstring (L"$FFDF"), MemoryRegionKeys::GetSwitches (MemoryRegionKeys::kRegionIo,  0xC000, cards, "Apple3"));
            Assert::AreEqual (std::wstring (L"$FFDF"), MemoryRegionKeys::GetSwitches (MemoryRegionKeys::kRegionRom, 0xF000, cards, "Apple3"));
        }


        //  The //c has no slots: its slot ranges are labeled with the built-in
        //  ports its firmware puts there.
        TEST_METHOD (TheIicsSlotRangesAreItsBuiltInPorts)
        {
            MemoryRegionKeys::SlotCards  cards;



            Assert::AreEqual (std::wstring (L"Serial port 1 (printer)"),     MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC098), cards, "Apple2c"));
            Assert::AreEqual (std::wstring (L"Disk port (IWM)"),             MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC0E0), cards, "Apple2c"));
            Assert::AreEqual (std::wstring (L"No device"),                   MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC0F0), cards, "Apple2c"));
            Assert::AreEqual (std::wstring (L"Slot 0: language card switches"), MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,   0xC080), cards, "Apple2c"));
            Assert::AreEqual (std::wstring (L"ROM: mouse firmware"),         MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::SlotRom, 0xC700), cards, "Apple2c"));
            Assert::AreEqual (std::wstring (L"ROM: serial port 2 firmware"), MemoryRegionKeys::GetRomLabel (MemoryRegionKeys::kRegionRom, 0xC200, cards, "Apple2c"));
            Assert::AreEqual (std::wstring (L"Slot 6: empty"),               MemoryRegionKeys::GetLabel (MemoryRegionKeys::GetKey (MemoryRegion::Io,      0xC0E0), cards, "Apple2eEnhanced"), L"a //e's slots stay slots");
        }


        //  The system ROM is outlined in its parts, each labeled with the part.
        TEST_METHOD (AWindowOutlinesEachPartOfTheRom)
        {
            MemoryEditModel  model;
            uint32_t         argb  = 0;
            uint16_t         basic = 0;
            uint16_t         mon   = 0;
            std::wstring     label;



            model.SetMachineId ("Apple2eEnhanced");
            Show (model, 0xF700, { MemoryRegion::Rom, MemoryRegion::Rom });

            basic = ReadRegion (model, 0xF7FF);
            mon   = ReadRegion (model, 0xF800);

            Assert::AreNotEqual (basic, mon, L"Applesoft and the Monitor are one outline");
            Assert::IsTrue      (model.TryGetRegionStyle (basic, argb, label));
            Assert::AreEqual    (std::wstring (L"ROM: Applesoft BASIC"), label);
            Assert::IsTrue      (model.TryGetRegionStyle (mon, argb, label));
            Assert::AreEqual    (std::wstring (L"ROM: Monitor"), label);
        }


        TEST_METHOD (OutlinesTakeTheirBytesAndTheMapsColors)
        {
            MemoryEditModel                 model;
            MemoryEditModel::RegionColors   colors  = { 0xFF000001, 0xFF000002, 0xFF000003, 0xFF000004, 0xFF000005 };
            uint32_t                        argb    = 0;
            std::wstring                    label;



            model.SetRegionColors (colors);

            Assert::IsTrue   (model.TryGetRegionStyle (MemoryEditModel::kRegionIo, argb, label));
            Assert::AreEqual (colors.io, argb);
            Assert::IsTrue   (model.TryGetRegionStyle (MemoryEditModel::GetRegionKey (MemoryRegion::SlotRom, 0xC600), argb, label));
            Assert::AreEqual (colors.rom, argb, L"a slot's ROM is not drawn in ROM's color");
            Assert::IsTrue   (model.TryGetRegionStyle (MemoryEditModel::kRegionLcBank2, argb, label));
            Assert::AreEqual (colors.lcBank2, argb);
            Assert::IsTrue   (model.TryGetRegionStyle (MemoryEditModel::kRegionAux, argb, label));
            Assert::AreEqual (colors.aux, argb);
            Assert::IsFalse  (model.TryGetRegionStyle (0, argb, label), L"main RAM is outlined");
        }


        TEST_METHOD (TheWindowTurnsOutlinesOnInTheThemesColors)
        {
            DxuiHexView              view;
            CassoTheme               theme  = CassoTheme::MakeSkeuomorphic();
            DebuggerTextColors::Set  colors = DebuggerTextColors::MakeFor (theme);
            MemoryPane               pane (1, &view, [] (int, Word) {}, [] (const DebuggerActionBuilder &) {}, [] (const std::string &) {});
            uint32_t                 argb   = 0;
            std::wstring             label;



            pane.Configure     (nullptr);
            pane.SetTextColors (colors);

            Assert::IsTrue   (view.IsShowingRegions(), L"the memory window left the outlines off");
            Assert::IsTrue   (view.GetSource()->TryGetRegionStyle (MemoryEditModel::kRegionRom, argb, label));
            Assert::AreEqual (colors.rom, argb);
            Assert::IsTrue   (view.GetSource()->TryGetRegionStyle (MemoryEditModel::kRegionLcBank1, argb, label));
            Assert::AreEqual (colors.mapLcBank1, argb);
        }
    };
}
