#include "Pch.h"

#include "../Dxui/MockDxuiPainter.h"
#include "Ui/Debugger/HeatMapReader.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"
#include "ControllerRig.h"
#include "Core/Cpu65C02Table.h"
#include "Debugger/AccessHeatMap.h"
#include "Debugger/HeatMapSymbols.h"
#include "Debugger/Reply.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DebuggerTextColors.h"
#include "Ui/Debugger/Panes/HeatMapView.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapOverlayTests
//
//  What the heat map draws over and inside its cells: a cell's value and its
//  opcode's form or bits once it is large enough, an operand byte dimmer
//  than its opcode, outlines for the PC, the stack pointer and breakpoints,
//  a tint for a symbol, and Blend's mixed colors with self-modifying code
//  set apart; and the snapshot's side of each.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (HeatMapOverlayTests)
    {
    public:

        static constexpr uint32_t  kBackground    = 0xFF000000;
        static constexpr uint32_t  kCold          = 0xFF303030;
        static constexpr uint32_t  kExecute       = 0xFFE0201C;   // the heat column's hottest run color, HeatStrip::GetScaleStops
        static constexpr uint32_t  kRead          = 0xFF9AEEFF;
        static constexpr uint32_t  kWrite         = 0xFFFFA6E8;
        static constexpr uint32_t  kPc            = 0xFFFFFF00;
        static constexpr uint32_t  kStack         = 0xFF00FFFF;
        static constexpr uint32_t  kBreakpoint    = 0xFFF04040;
        static constexpr uint32_t  kReadWatch     = 0xFF80FF80;
        static constexpr uint32_t  kWriteWatch    = 0xFFFF8000;
        static constexpr uint32_t  kSymbol        = 0xFF40C0C0;
        static constexpr uint32_t  kSelfModifying = 0xFFE000E0;
        static constexpr size_t    kCount         = (size_t) HeatMapSections::kAddressCount;

        using Mode      = HeatMapView::Mode;
        using BreakKind = HeatMapView::BreakKind;

        static HeatMapView::Palette MakePalette()
        {
            HeatMapView::Palette  palette;



            palette.background    = kBackground;
            palette.cold          = kCold;
            palette.execute       = kExecute;
            palette.read          = kRead;
            palette.write         = kWrite;
            palette.pc            = kPc;
            palette.stack         = kStack;
            palette.breakpoint    = kBreakpoint;
            palette.readWatch     = kReadWatch;
            palette.writeWatch    = kWriteWatch;
            palette.symbol        = kSymbol;
            palette.selfModifying = kSelfModifying;
            return palette;
        }

        static void Place (HeatMapView & view)
        {
            DxuiDpiScaler  scaler;



            view.SetPalette (MakePalette());
            view.Layout (RECT { 0, 0, 600, 400 }, scaler);
        }

        static void Paint (HeatMapView & view, MockDxuiTextRenderer & text)
        {
            MockDxuiPainter  painter;
            MockDxuiTheme    theme;



            text.Reset();
            view.Paint (painter, text, theme);
        }

        static bool HasText (const MockDxuiTextRenderer & text, const std::wstring & wanted)
        {
            return std::ranges::any_of (text.Calls(), [&wanted] (const RecordedTextCall & call)
            {
                return call.kind == RecordedTextKind::DrawString && call.text == wanted;
            });
        }

        static bool Contains (const std::wstring & text, const std::wstring & part)
        {
            return text.find (part) != std::wstring::npos;
        }



        TEST_METHOD (DetailShowsOnlyWhereACellHoldsLegibleText)
        {
            HeatMapView::Detail  tiny   = HeatMapCellText::GetDetail (14, 14, 13.0f, 9.0f, 2.0f);
            HeatMapView::Detail  one    = HeatMapCellText::GetDetail (20, 20, 13.0f, 9.0f, 2.0f);
            HeatMapView::Detail  narrow = HeatMapCellText::GetDetail (30, 64, 13.0f, 9.0f, 2.0f);
            HeatMapView::Detail  two    = HeatMapCellText::GetDetail (64, 64, 13.0f, 9.0f, 2.0f);



            Assert::AreEqual (0, tiny.lines,   L"too small for 9-pixel text");
            Assert::AreEqual (1, one.lines,    L"room for the value");
            Assert::IsTrue   (one.fontPx >= 9.0f && one.fontPx <= 13.0f);
            Assert::AreEqual (1, narrow.lines, L"tall enough for two lines, too narrow for the second");
            Assert::AreEqual (2, two.lines);
            Assert::AreEqual (10.0f, two.fontPx, L"ten characters across 60 pixels");
        }



        TEST_METHOD (TheSecondLineIsTheOpcodesFormOrTheBits)
        {
            Assert::AreEqual (std::wstring (L"LDA (..),Y"), HeatMapCellText::GetDetailLine (0xB1, true,  "LDA (..),Y"));
            Assert::AreEqual (std::wstring (L"01011010"),   HeatMapCellText::GetDetailLine (0x5A, false, "LSR ....,X"), L"data, its bits");
            Assert::AreEqual (std::wstring (L"00000010"),   HeatMapCellText::GetDetailLine (0x02, true,  ""),           L"no form known");
        }



        TEST_METHOD (DetailTextTakesWhicheverThemeColorStandsOutFromTheCell)
        {
            constexpr uint32_t  kText = 0xFFF0F0F0;
            constexpr uint32_t  kPage = 0xFF101010;



            Assert::AreEqual (kPage, HeatMapCellText::GetDetailTextColor (0xFFFFE000, kText, kPage), L"on a bright cell, the page's color");
            Assert::AreEqual (kText, HeatMapCellText::GetDetailTextColor (0xFF303030, kText, kPage), L"on a dim cell, the text's");
        }



        TEST_METHOD (OpcodeFormsPutEachOperandByteAsADot)
        {
            const Microcode  * set = GetCpu65C02InstructionSet();



            Assert::AreEqual (std::string ("LDA (..),Y"),   HeatMapReader::GetOpcodeForm (set, 0xB1));
            Assert::AreEqual (std::string ("LDA #.."),      HeatMapReader::GetOpcodeForm (set, 0xA9));
            Assert::AreEqual (std::string ("LDA ...."),     HeatMapReader::GetOpcodeForm (set, 0xAD));
            Assert::AreEqual (std::string ("JMP (....,X)"), HeatMapReader::GetOpcodeForm (set, 0x7C));
            Assert::AreEqual (std::string ("INX"),          HeatMapReader::GetOpcodeForm (set, 0xE8));
        }



        //  An address outside the ranges on the map has no cell, so the map
        //  is not zoomed for it.
        TEST_METHOD (AnAddressOffTheMapChangesNothing)
        {
            HeatMapView  view;
            int          before = 0;



            Place (view);
            view.SetRanges ({ { L"Hi-res page 1", 0x2000, 0x2000 } });
            Place (view);
            before = view.GetCellPx();

            Assert::IsFalse  (view.ShowAddress (0xC600));
            Assert::AreEqual (before, view.GetCellPx());

            Assert::IsTrue   (view.ShowAddress (0x2100));
            Assert::AreEqual (HeatMapGrid::kMaxCellPx, view.GetCellPx());
        }


        TEST_METHOD (ZoomedAllTheWayInACellShowsItsValueAndSecondLine)
        {
            HeatMapView           view;
            MockDxuiTextRenderer  text;
            std::vector<Byte>     execute (kCount, 0);
            std::vector<Byte>     opcodes (kCount, 0);
            std::vector<int16_t>  values  (kCount, -1);
            auto                  forms   = std::make_shared<std::vector<std::string>> (256);



            Place (view);

            // $0000: LDA #$41, run; $0002 cannot be read.
            values[0]       = 0xA9;
            values[1]       = 0x41;
            execute[0]      = 200;
            execute[1]      = 200;
            opcodes[0]      = 1;
            (*forms)[0xA9]  = "LDA #..";

            view.SetOpcodes     (opcodes);
            view.SetValues      (values);
            view.SetOpcodeForms (forms);
            view.SetLevels      (execute, {}, {});

            Paint (view, text);
            Assert::IsFalse (HasText (text, L"A9"), L"three-pixel cells hold no text");

            view.ZoomAt ({ 300, 200 }, 40.0f);
            view.ScrollBy (-1000000);
            Paint (view, text);

            Assert::AreEqual (HeatMapGrid::kMaxCellPx, view.GetCellPx());
            Assert::IsTrue  (HasText (text, L"LDA #$41"), L"the instruction across its opcode's and operand's cells");
            Assert::IsTrue  (HasText (text, L"A9 41"),    L"its bytes under it");
            Assert::IsFalse (HasText (text, L"01000001"), L"the operand drawn as part of the instruction");
            Assert::IsFalse (HasText (text, L"FF"),       L"a byte not known shows nothing");
        }



        //  A row's cells differ by a pixel in width, and text that fits only
        //  the wider ones is drawn in no cell.
        TEST_METHOD (EveryCellOfARowHasItsValueOrNoneDoes)
        {
            MockDxuiTextRenderer  text;
            DxuiDpiScaler         scaler;
            std::vector<int16_t>  values (kCount, 0x41);



            for (long width : { 480L, 600L, 777L, 1111L })
            {
                HeatMapView  view;
                bool         wasDrawn = false;

                view.SetPalette (MakePalette());
                view.Layout (RECT { 0, 0, width, 160 }, scaler);
                view.SetValues (values);

                for (int cellPx = 8; cellPx <= HeatMapGrid::kMaxCellPx; cellPx++)
                {
                    std::vector<RECT>  cells;
                    long               drawn = 0;

                    view.ZoomTo (cellPx);
                    view.ScrollBy (-1000000);
                    Paint (view, text);

                    for (int column = 0; column < view.GetColumns(); column++)
                    {
                        cells.push_back (view.GetCellRect ((Word) column));
                    }

                    drawn = (long) std::ranges::count_if (cells, [&text] (const RECT & cell)
                    {
                        return std::ranges::any_of (text.Calls(), [&cell] (const RecordedTextCall & call)
                        {
                            return call.kind == RecordedTextKind::DrawString && call.text == L"41" && call.x >= (float) cell.left && call.x < (float) cell.right &&
                                   call.y >= (float) cell.top && call.y < (float) cell.bottom;
                        });
                    });

                    Assert::IsTrue (drawn == 0 || drawn == (long) cells.size(), std::format (L"{} px wide at {} px: {} of {}", width, cellPx, drawn, cells.size()).c_str());

                    wasDrawn = wasDrawn || drawn > 0;
                }

                Assert::IsTrue (wasDrawn, L"the values are drawn at some zoom");
            }
        }



        //  JMP's opcode inside EOR's operand, both run: two instructions
        //  can't be drawn over the same bytes, so EOR is not drawn whole.
        TEST_METHOD (AnInstructionOverAnotherIsNotDrawnAcrossIt)
        {
            HeatMapView           view;
            MockDxuiTextRenderer  text;
            std::vector<Byte>     execute (kCount, 0);
            std::vector<Byte>     opcodes (kCount, 0);
            std::vector<int16_t>  values  (kCount, -1);
            auto                  forms   = std::make_shared<std::vector<std::string>> (256);



            Place (view);
            view.ZoomAt ({ 300, 200 }, 40.0f);
            view.ScrollBy (-1000000);

            values[0]      = 0x59;
            values[1]      = 0xD5;
            values[2]      = 0x4C;
            values[3]      = 0x05;
            values[4]      = 0xD8;
            opcodes[0]     = 1;
            opcodes[2]     = 1;
            (*forms)[0x59] = "EOR ....,Y";
            (*forms)[0x4C] = "JMP ....";

            std::fill_n (execute.begin(), 5, (Byte) 200);

            view.SetOpcodes     (opcodes);
            view.SetValues      (values);
            view.SetOpcodeForms (forms);
            view.SetLevels      (execute, {}, {});
            Paint (view, text);

            Assert::IsFalse (HasText (text, L"EOR $4CD5,Y"));
            Assert::IsFalse (HasText (text, L"$4CD5,Y"));
            Assert::IsTrue  (HasText (text, L"JMP $D805") || HasText (text, L"JMP"));
        }



        //  An address run in a bank its byte isn't read from has no
        //  instruction: the byte there is another one.
        TEST_METHOD (CodeRunInAnotherBankIsNotDrawnAsInstructions)
        {
            HeatMapView           view;
            MockDxuiTextRenderer  text;
            std::vector<Byte>     execute (kCount, 0);
            std::vector<Byte>     opcodes (kCount, 0);
            std::vector<int16_t>  values  (kCount, -1);
            auto                  forms   = std::make_shared<std::vector<std::string>> (256);



            Place (view);
            view.ZoomAt ({ 300, 200 }, 40.0f);
            view.ScrollBy (-1000000);

            values[0]      = 0xA9;
            values[1]      = 0x41;
            opcodes[0]     = 1;
            execute[0]     = 200;
            execute[1]     = 200;
            (*forms)[0xA9] = "LDA #..";

            view.SetOpcodes      (opcodes);
            view.SetInstructions (std::vector<Byte> (kCount, 0));
            view.SetValues       (values);
            view.SetOpcodeForms  (forms);
            view.SetLevels       (execute, {}, {});
            Paint (view, text);

            Assert::IsFalse (HasText (text, L"LDA #$41"));
            Assert::IsTrue  (HasText (text, L"A9"), L"its byte alone");
        }



        TEST_METHOD (AnInstructionPastTheEndOfItsRowIsSplitAtItsMnemonic)
        {
            HeatMapView           view;
            MockDxuiTextRenderer  text;
            std::vector<Byte>     execute (kCount, 0);
            std::vector<Byte>     opcodes (kCount, 0);
            std::vector<int16_t>  values  (kCount, -1);
            auto                  forms   = std::make_shared<std::vector<std::string>> (256);
            Word                  at      = 0;
            RECT                  first   = {};
            RECT                  second  = {};
            int                   drawn   = 0;
            auto                  isRing  = [&text] (const RECT & cell)
            {
                return std::ranges::any_of (text.Calls(), [&cell] (const RecordedTextCall & call)
                {
                    return call.kind == RecordedTextKind::FillRect && call.argb == kPc &&
                           call.x == (float) (cell.left - HeatMapSections::kStreetPx) && call.y == (float) (cell.top - HeatMapSections::kStreetPx);
                });
            };



            Place (view);
            view.ZoomAt ({ 300, 200 }, 40.0f);
            view.ScrollBy (-1000000);

            // LDA $C000 at the last address of the first row, its operand on the second.
            at                    = (Word) (view.GetColumns() - 1);
            values[at]            = 0xAD;
            values[at + 1]        = 0x00;
            values[at + 2]        = 0xC0;
            execute[at]           = 200;
            execute[at + 1]       = 200;
            execute[at + 2]       = 200;
            opcodes[at]           = 1;
            (*forms)[0xAD]        = "LDA ....";

            view.SetOpcodes     (opcodes);
            view.SetValues      (values);
            view.SetOpcodeForms (forms);
            view.SetLevels      (execute, {}, {});
            view.SetCpuMarks    (at, std::nullopt);
            Paint (view, text);

            drawn = (int) std::ranges::count_if (text.Calls(), [] (const RecordedTextCall & call)
            {
                return call.kind == RecordedTextKind::DrawString && call.text == L"LDA $C000";
            });

            first  = view.GetCellRect (at);
            second = view.GetCellRect ((Word) (at + 1));

            Assert::AreEqual (0,    drawn,                     L"the instruction split between its pieces");
            Assert::IsTrue   (HasText (text, L"LDA"),          L"the mnemonic in the first");
            Assert::IsTrue   (HasText (text, L"$C000"),        L"the operand in the second");
            Assert::IsTrue   (HasText (text, L"00 C0"),        L"over the operand's bytes");
            Assert::IsTrue   (second.top > first.top,          L"the operand starts the next row");
            Assert::IsFalse  (HasText (text, L"00"),           L"the operand drawn as part of the instruction");
            Assert::IsTrue   (isRing (first),                  L"the PC's ring around the first piece");
            Assert::IsTrue   (isRing (second),                 L"and around the second");
            Assert::IsTrue   (view.GetTipText (at).starts_with (L"LDA $C000  (AD 00 C0)\n"), L"the tip starts with the instruction and its bytes");
            Assert::AreEqual ((int) at, (int) *view.GetPickAt (POINT { (second.left + second.right) / 2, (second.top + second.bottom) / 2 }),
                              L"a point over an operand picks the instruction");
        }



        TEST_METHOD (AnOpcodeIsMarkedWhereItWasFetchedAndItsOperandsAreNot)
        {
            AccessHeatMap      map;
            std::vector<Byte>  marks;



            map.Start (GetCpu65C02InstructionSet(), 0);

            // $0300: LDA $2000, the opcode read, fetched, then its operands.
            map.OnWatchedAccess (0x0300, 0, BusAccess::Read, std::nullopt);
            map.OnFetch (0x0300, 0xAD);
            map.OnWatchedAccess (0x0301, 0, BusAccess::Read, std::nullopt);
            map.OnWatchedAccess (0x0302, 0, BusAccess::Read, std::nullopt);

            map.GetOpcodeMarks (HeatSpace::Cpu, marks);
            Assert::AreEqual (kCount, marks.size());
            Assert::AreEqual ((Byte) 1, marks[0x0300]);
            Assert::AreEqual ((Byte) 0, marks[0x0301]);
            Assert::AreEqual ((Byte) 0, marks[0x0302]);

            map.Reset();
            map.GetOpcodeMarks (HeatSpace::Cpu, marks);
            Assert::AreEqual ((Byte) 0, marks[0x0300], L"Reset clears them");

            map.Stop();
            map.GetOpcodeMarks (HeatSpace::Cpu, marks);
            Assert::IsTrue (marks.empty(), L"off, none");
        }



        TEST_METHOD (AnOperandByteIsDrawnAsHotAsItsOpcode)
        {
            HeatMapView        view;
            std::vector<Byte>  execute (kCount, 0);
            std::vector<Byte>  opcodes (kCount, 0);



            Place (view);

            execute[0x0300] = 255;
            execute[0x0301] = 255;
            execute[0x0302] = 255;

            view.SetLevels (execute, {}, {});
            Assert::AreEqual (kExecute, view.GetCellColor (0x0301), L"no opcodes known, every byte is code");

            opcodes[0x0300] = 1;
            view.SetOpcodes (opcodes);
            view.SetLevels  (execute, {}, {});

            Assert::AreEqual (kExecute, view.GetCellColor (0x0300));
            Assert::AreEqual (kExecute, view.GetCellColor (0x0301), L"an operand, as hot as its opcode");
            Assert::AreEqual (kExecute, view.GetCellColor (0x0302));
            Assert::IsTrue   (Contains (view.GetTipText (0x0301), L"executed as an operand"));
            Assert::IsFalse  (Contains (view.GetTipText (0x0300), L"as an operand"));
        }



        TEST_METHOD (ThePcAndTheStackPointerAreOutlinedAndSaySo)
        {
            HeatMapView           view;
            MockDxuiTextRenderer  text;
            RECT                  cell     = {};
            bool                  isFramed = false;
            std::wstring          tag;
            uint32_t              argb     = 0;



            Place (view);
            view.SetCpuMarks (Word (0x0302), Word (0x01FD));

            Assert::IsTrue (std::vector<uint32_t> { kPc }    == view.GetOutlineColors (0x0302));
            Assert::IsTrue (std::vector<uint32_t> { kStack } == view.GetOutlineColors (0x01FD));
            Assert::IsTrue (view.GetOutlineColors (0x0303).empty());
            view.GetTipTag (0x0302, tag, argb);
            Assert::AreEqual (std::wstring (L"PC"), tag, L"a tag on the tip's first line, not a line that comes and goes");
            Assert::AreEqual (kPc, argb);
            view.GetTipTag (0x01FD, tag, argb);
            Assert::AreEqual (std::wstring (L"SP"), tag);
            Assert::IsFalse  (Contains (view.GetTipText (0x0302), L"\nPC"));
            view.GetTipTag (0x0303, tag, argb);
            Assert::IsTrue   (tag.empty());

            Paint (view, text);
            cell     = view.GetCellRect (0x0302);
            isFramed = std::ranges::any_of (text.Calls(), [&cell] (const RecordedTextCall & call)
            {
                return call.kind == RecordedTextKind::FillRect && call.argb == kPc &&
                       call.x == (float) (cell.left - HeatMapSections::kStreetPx) && call.y == (float) (cell.top - HeatMapSections::kStreetPx);
            });

            Assert::IsTrue (isFramed, L"a ring in the street around the PC's cell");
        }



        TEST_METHOD (TheSnapshotCarriesTheBytesTheOpcodesTheFormsAndThePcAndStack)
        {
            ControllerRig         rig;
            DebuggerViewSnapshot  snapshot;
            HeatMapOptions        options;
            Byte                  sp = 0;



            rig.view.GetHeatMap().SetHeatMapShown (true);
            snapshot = rig.view.Build (rig.controller.GetSession());

            //  LDA #$41 at $0300.
            rig.machine.GetRunner().StepOne();
            snapshot = rig.view.Build (rig.controller.GetSession());
            sp       = rig.controller.GetSession().GetTarget().GetRegisters().sp;

            Assert::AreEqual (kCount, snapshot.heatMap.values.size());
            Assert::AreEqual ((int16_t) 0xA9, snapshot.heatMap.values[0x0300]);
            Assert::AreEqual ((int16_t) 0x41, snapshot.heatMap.values[0x0301]);
            Assert::IsTrue   (snapshot.heatMap.values[0xC000] >= 0,          L"I/O is read by its side-effect-free peek");
            Assert::AreEqual (MemoryRegionKeys::kRegionIo,                    snapshot.heatMap.regions[0xC000]);
            Assert::AreEqual ((uint16_t) (MemoryRegionKeys::kRegionSlotIo + 6), snapshot.heatMap.regions[0xC0E0], L"slot 6's I/O is a separate range");
            Assert::AreEqual ((uint16_t) 0,                                   snapshot.heatMap.regions[0x0300], L"main RAM is in none");
            Assert::AreEqual ((Byte) 1,       snapshot.heatMap.opcodes[0x0300]);
            Assert::AreEqual ((Byte) 0,       snapshot.heatMap.opcodes[0x0301]);
            Assert::IsTrue   (snapshot.heatMap.pc    == Word (0x0302));
            Assert::IsTrue   (snapshot.heatMap.stack == Word (0x0100 | sp));
            Assert::IsNotNull (snapshot.heatMap.opcodeForms.get());
            Assert::AreEqual (std::string ("LDA #.."), (*snapshot.heatMap.opcodeForms)[0xA9]);

            options.bank = HeatMapOptions::Bank::Main;
            rig.view.GetHeatMap().SetHeatMapOptions (options);
            snapshot = rig.view.Build (rig.controller.GetSession());

            Assert::IsTrue   (snapshot.heatMap.pc == Word (0x0302), L"the code is in main RAM");
            Assert::AreEqual ((int16_t) 0xA9, snapshot.heatMap.values[0x0300], L"main RAM's own byte");

            options.bank = HeatMapOptions::Bank::Aux;
            rig.view.GetHeatMap().SetHeatMapOptions (options);
            snapshot = rig.view.Build (rig.controller.GetSession());

            Assert::IsFalse  (snapshot.heatMap.pc.has_value(), L"not in aux RAM");
            Assert::IsTrue   (snapshot.heatMap.values[0x0300] >= 0, L"aux RAM's byte, read from its buffer");
        }



        //  An opcode run in the language card's RAM is an instruction while
        //  reads of its address are of that RAM, and isn't once they are of ROM.
        TEST_METHOD (TheSnapshotsInstructionsAreInTheBankTheBytesAreReadFrom)
        {
            ControllerRig         rig;
            DebuggerViewSnapshot  snapshot;
            Cpu6502Registers      registers;



            rig.view.GetHeatMap().SetHeatMapShown (true);
            snapshot = rig.view.Build (rig.controller.GetSession());

            (void) rig.machine.GetMemoryBus().ReadByte (0xC08B);
            (void) rig.machine.GetMemoryBus().ReadByte (0xC08B);
            rig.machine.GetMemoryBus().WriteByte (0xE000, 0xEA);

            registers    = rig.controller.GetSession().GetTarget().GetRegisters();
            registers.pc = 0xE000;
            rig.controller.GetSession().GetTarget().SetRegisters (registers);
            rig.machine.GetRunner().StepOne();
            snapshot = rig.view.Build (rig.controller.GetSession());

            Assert::AreEqual ((Byte) 1,       snapshot.heatMap.opcodes     [0xE000]);
            Assert::AreEqual ((Byte) 1,       snapshot.heatMap.instructions[0xE000]);
            Assert::AreEqual ((int16_t) 0xEA, snapshot.heatMap.values      [0xE000]);

            (void) rig.machine.GetMemoryBus().ReadByte (0xC08A);
            snapshot = rig.view.Build (rig.controller.GetSession());

            Assert::AreEqual ((Byte) 1, snapshot.heatMap.opcodes     [0xE000], L"the address was run");
            Assert::AreEqual ((Byte) 0, snapshot.heatMap.instructions[0xE000], L"the ROM's byte wasn't");
        }



        TEST_METHOD (BreakpointKindsFollowTheBreakpoint)
        {
            BreakpointInfo  info;



            info.kind = BreakpointKind::Address;
            Assert::IsTrue (HeatMapCells::GetBreakKind (info) == BreakKind::Execute);

            info.enabled = false;
            Assert::IsFalse (HeatMapCells::GetBreakKind (info).has_value(), L"disabled, not outlined");

            info.enabled = true;
            info.kind    = BreakpointKind::Memory;
            info.access  = WatchAccess::Read;
            Assert::IsTrue (HeatMapCells::GetBreakKind (info) == BreakKind::Read);

            info.access = WatchAccess::Write;
            Assert::IsTrue (HeatMapCells::GetBreakKind (info) == BreakKind::Write);

            info.access = WatchAccess::ReadWrite;
            Assert::IsTrue (HeatMapCells::GetBreakKind (info) == BreakKind::ReadWrite);

            info.kind = BreakpointKind::MemoryValue;
            Assert::IsTrue (HeatMapCells::GetBreakKind (info) == BreakKind::Write);

            info.kind = BreakpointKind::Opcode;
            Assert::IsFalse (HeatMapCells::GetBreakKind (info).has_value(), L"on no address");
        }



        TEST_METHOD (BreakpointsAreOutlinedInTheirKindsColorsAndListedInTheTip)
        {
            HeatMapView  view;



            Place (view);
            view.SetCpuMarks    (Word (0x0300), std::nullopt);
            view.SetBreakpoints ({ { 1, 0x0300, 0x0300, BreakKind::Execute   },
                                   { 2, 0x0400, 0x0401, BreakKind::Write     },
                                   { 3, 0x0500, 0x0500, BreakKind::ReadWrite },
                                   { 4, 0x0600, 0x0600, BreakKind::Read      },
                                   { 5, 0xD100, 0xD100, BreakKind::Execute   } });

            Assert::IsTrue (std::vector<uint32_t> { kPc, kBreakpoint }         == view.GetOutlineColors (0x0300));
            Assert::IsTrue (std::vector<uint32_t> { kWriteWatch }              == view.GetOutlineColors (0x0401));
            Assert::IsTrue (std::vector<uint32_t> { kReadWatch, kWriteWatch }  == view.GetOutlineColors (0x0500));
            Assert::IsTrue (std::vector<uint32_t> { kReadWatch }               == view.GetOutlineColors (0x0600));
            Assert::IsTrue (view.GetOutlineColors (0x0402).empty());

            Assert::IsTrue (Contains (view.GetTipText (0x0300), L"\nBreakpoint #1"));
            Assert::IsTrue (Contains (view.GetTipText (0x0400), L"\nWrite data breakpoint #2"));
            Assert::IsTrue (Contains (view.GetTipText (0x0500), L"\nRead and write data breakpoint #3"));
            Assert::IsTrue (Contains (view.GetTipText (0x0600), L"\nRead data breakpoint #4"));

            //  In main RAM's view, a breakpoint at $D100 marks both language
            //  card banks the CPU reaches there.
            view.SetShownBank (HeatMapOptions::Bank::Main, true);

            Assert::IsTrue (std::vector<uint32_t> { kBreakpoint } == view.GetOutlineColors (0xC100), L"bank 1, held at $C000");
            Assert::IsTrue (std::vector<uint32_t> { kBreakpoint } == view.GetOutlineColors (0xD100), L"bank 2");
        }



        TEST_METHOD (AnAddressWithASymbolIsTintedAndNamedInTheTip)
        {
            HeatMapView                      view;
            std::shared_ptr<HeatMapSymbols>  symbols = std::make_shared<HeatMapSymbols>();
            uint32_t                         tinted  = DxuiColor::Mix (kCold, kSymbol, HeatMapCells::kSymbolTint) | 0xFF000000u;



            symbols->Add ("COUT",  0xFDED);
            symbols->Add ("WIDTH", 0x0010, 0, false, true);

            Place (view);
            view.SetLevels  ({}, {}, {});
            view.SetSymbols (symbols);

            Assert::AreEqual (tinted, view.GetCellColor (0xFDED));
            Assert::AreEqual (kCold,  view.GetCellColor (0x0010), L"a constant is no address");
            Assert::IsTrue   (Contains (view.GetTipText (0xFDED), L"\nSymbol COUT"));
        }



        //  Main RAM's view marks the zero page's symbols and breakpoints, and
        //  ROM's view, with no ROM below $C100, marks only those in ROM.
        TEST_METHOD (TheRomViewHasNoMarksBelowTheRom)
        {
            using Bank = HeatMapOptions::Bank;

            HeatMapView                      view;
            std::shared_ptr<HeatMapSymbols>  symbols = std::make_shared<HeatMapSymbols>();
            uint32_t                         tinted  = DxuiColor::Mix (kCold, kSymbol, HeatMapCells::kSymbolTint) | 0xFF000000u;



            symbols->Add ("CH",   0x0024);
            symbols->Add ("COUT", 0xFDED);

            Place (view);
            view.SetShownBank   (Bank::Main, true);
            view.SetLevels      ({}, {}, {});
            view.SetSymbols     (symbols);
            view.SetBreakpoints ({ { 7, 0x0024, 0x0024, HeatMapCells::BreakKind::Read }, { 8, 0xFDED, 0xFDED, HeatMapCells::BreakKind::Execute } });

            Assert::AreEqual (tinted, view.GetCellColor (0x0024));
            Assert::IsTrue   (Contains (view.GetTipText (0x0024), L"#7"));

            view.SetShownBank (Bank::Rom, true);
            view.SetLevels    ({}, {}, {});

            Assert::AreEqual (kCold,  view.GetCellColor (0x0024));
            Assert::IsFalse  (Contains (view.GetTipText (0x0024), L"#7"));
            Assert::IsFalse  (Contains (view.GetTipText (0x0024), L"Symbol CH"));
            Assert::AreEqual (tinted, view.GetCellColor (0xFDED));
            Assert::IsTrue   (Contains (view.GetTipText (0xFDED), L"#8"));
            Assert::IsTrue   (Contains (view.GetTipText (0xFDED), L"Symbol COUT"));
        }



        //  With regions, the map is cut into sections at their fixed starts,
        //  each starting a row under a header. A section is outlined in its range's
        //  color with its label on the top edge, a slot's by its card and a
        //  built-in range's in RAM by its name; a cell
        //  with a symbol has its name over its value, and an I/O byte's value
        //  is in I/O's color.
        TEST_METHOD (ZoomedInTheMapIsCutIntoLabeledSections)
        {
            HeatMapView                      view;
            MockDxuiTextRenderer             text;
            std::shared_ptr<HeatMapSymbols>  symbols = std::make_shared<HeatMapSymbols>();
            std::vector<int16_t>             values  (kCount, -1);
            std::vector<uint16_t>            regions (kCount, 0);
            MemoryRegionKeys::Colors         colors;
            MemoryRegionKeys::SlotCards      cards;
            uint32_t                         stroke  = DxuiColor::ComputeInkForContrast (DxuiColor::Mix (kBackground | 0xFF000000u, colors.io, 0.6f) | 0xFF000000u,
                                                                                         kBackground | 0xFF000000u, HeatMapPainter::kMinLineContrast) | 0xFF000000u;
            RECT                             first   = {};
            auto                             findInk = [&text] (const std::wstring & wanted)
            {
                for (const RecordedTextCall & call : text.Calls())
                {
                    if (call.kind == RecordedTextKind::DrawString && call.text == wanted)
                    {
                        return call.argb;
                    }
                }

                return 0u;
            };
            auto                             findBand = [&view] (Word start)
            {
                for (const HeatMapView::Band & band : view.GetBands())
                {
                    if (band.first == start)
                    {
                        return band;
                    }
                }

                return HeatMapView::Band {};
            };



            for (uint32_t address = 0xC000; address < 0xC100; address++)
            {
                values[address]  = 0xC1;
                regions[address] = MemoryRegionKeys::GetKey (MemoryRegion::Io, (Word) address);
            }

            symbols->Add ("KBD", 0xC000);
            cards[2] = "Super Serial Card";

            Place (view);
            view.SetLevels       ({}, {}, {});
            view.SetValues       (values);
            view.SetSymbols      (symbols);
            view.SetRegionColors (colors);
            view.SetSlotCards    (cards);
            Assert::IsFalse (view.IsSplit(), L"without regions, one range");

            view.SetRegions (regions);
            Assert::IsTrue   (view.IsSplit(), L"with regions, cut into sections at any size");

            view.ZoomAt ({ 300, 200 }, 40.0f);
            Assert::IsTrue   (view.IsSplit(), L"and zoomed in");
            Assert::AreEqual ((size_t) (HeatMapSections::GetSectionStarts().size() + 1), view.GetBands().size());
            Assert::AreEqual ((int) 0x0080, findBand (0xC000).count, L"the I/O to $C07F");
            Assert::AreEqual ((int) 0x0010, findBand (0xC0A0).count, L"slot 2's sixteen addresses");
            Assert::AreEqual ((int) 0x0100, findBand (0x0000).count, L"zero page, a separate section");
            Assert::AreEqual ((int) 0x2000, findBand (0x2000).count, L"hi-res page 1");
            Assert::AreEqual ((int) 0x6000, findBand (0x6000).count, L"the RAM after hi-res page 2 to the I/O");

            view.ScrollBy ((int) (view.GetCellRect (0xC000).top - view.GetMapRect().top - 60));
            first = view.GetCellRect (0xC090);
            Assert::AreEqual (view.GetCellRect (0xC000).left, first.left, L"a section starts a row at the first column");
            Assert::IsTrue   (first.top - view.GetCellRect (0xC08F).bottom > HeatMapSections::kStreetPx, L"under a header's room");

            Paint (view, text);

            Assert::IsTrue   (HasText (text, L"KBD"),                         L"the symbol's name in its cell");
            Assert::IsTrue   (HasText (text, L"I/O"),                         L"the I/O section's label");
            Assert::AreEqual (DebuggerTextColors::GetReadable (colors.io, view.GetCellColor (0xC000) | 0xFF000000u), findInk (L"C1"), L"an I/O value in I/O's color");
            Assert::IsTrue   (std::ranges::any_of (text.Calls(), [stroke] (const RecordedTextCall & call) { return call.kind == RecordedTextKind::DrawLine && call.argb == stroke; }),
                              L"the section outlined in its color");

            view.ScrollBy ((int) (view.GetCellRect (0xC0A0).top - view.GetMapRect().top - 60));
            Paint (view, text);
            Assert::IsTrue   (HasText (text, L"Slot 2: Super Serial Card"),   L"slot 2's section by its card");

            view.ScrollBy ((int) (view.GetCellRect (0x0000).top - view.GetMapRect().top - 60));
            Paint (view, text);
            Assert::IsTrue   (HasText (text, L"Zero page"),                   L"a built-in range's section by its name");
            first = view.GetCellRect (0x0000);
            Assert::IsTrue   (std::ranges::any_of (text.Calls(), [first] (const RecordedTextCall & call)
                              {
                                  return call.kind == RecordedTextKind::DrawLine && call.y < (float) first.top && call.height < (float) first.top && call.x < (float) first.left;
                              }), L"a section of RAM is boxed too");
            Assert::AreEqual (std::wstring (L"Text page 1"), HeatMapSections::GetRamLabel (0x0400));
            Assert::AreEqual (std::wstring (L"RAM"),         HeatMapSections::GetRamLabel (0x0300), L"between the built-in ranges");

            view.SetRegions ({});
            Assert::IsFalse  (view.IsSplit(), L"a bank with no regions is one range again");
            Assert::AreEqual ((size_t) 1, view.GetBands().size());
        }



        //  A tip's first line is what the cell contains: an instruction and
        //  its bytes after any symbol, or the symbol or "Value" and the byte.
        //  The tip is framed in the cell's range, a ROM byte's with its ROM.
        TEST_METHOD (ATipStartsWithTheCellsContentsInItsRangesFrame)
        {
            HeatMapView                      view;
            std::shared_ptr<HeatMapSymbols>  symbols = std::make_shared<HeatMapSymbols>();
            std::vector<Byte>                opcodes (kCount, 0);
            std::vector<int16_t>             values  (kCount, -1);
            std::vector<uint16_t>            regions (kCount, 0);
            auto                             forms   = std::make_shared<std::vector<std::string>> (256);
            std::wstring                     label;
            uint32_t                         argb    = 0;



            values[0xC000]  = 0xC1;
            values[0x0300]  = 0x2C;
            values[0x0301]  = 0x1F;
            values[0x0302]  = 0xC0;
            values[0x0303]  = 0x42;
            values[0xF800]  = 0x4A;
            opcodes[0x0300] = 1;
            (*forms)[0x2C]  = "BIT ....";
            regions[0xC000] = MemoryRegionKeys::kRegionIo;
            regions[0xF800] = MemoryRegionKeys::kRegionRom;

            symbols->Add ("KBD",     0xC000);
            symbols->Add ("LOOP",    0x0300);
            symbols->Add ("RD80COL", 0xC01F);

            Place (view);
            view.SetOpcodes     (opcodes);
            view.SetValues      (values);
            view.SetOpcodeForms (forms);
            view.SetSymbols     (symbols);
            view.SetRegions     (regions);
            view.SetMachineId   ("Apple2eEnhanced");
            view.SetLevels      ({}, {}, {});

            Assert::AreEqual (std::wstring (L"KBD: C1"),                         view.GetContentsLine (0xC000));
            Assert::AreEqual (std::wstring (L"LOOP: BIT RD80COL  (2C 1F C0)"),   view.GetContentsLine (0x0300));
            Assert::AreEqual (std::wstring (L"Value: 42"),                       view.GetContentsLine (0x0303));
            Assert::IsTrue   (view.GetContentsLine (0x0400).empty(),                              L"a byte not known");
            Assert::IsTrue   (view.GetTipText (0xC000).starts_with (L"KBD: C1\n"));

            view.GetTipFrame (0xF800, label, argb);
            Assert::AreEqual (std::wstring (L"ROM: Monitor"), label);
            Assert::AreEqual (MemoryRegionKeys::Colors().rom, argb);

            view.GetTipFrame (0xC000, label, argb);
            Assert::AreEqual (std::wstring (L"I/O"), label);

            view.GetTipFrame (0x0303, label, argb);
            Assert::AreEqual (std::wstring (L"RAM"), label);
            Assert::AreEqual (0u, argb, L"in the tip's colors");
        }



        //  The ranges are cut at every start inside them; a range no start is
        //  inside is left whole, a section only in all of memory.
        //  A range's outline has its left line in the street before the first
        //  column, which is inside the clip the overlays are drawn in.
        TEST_METHOD (ARangesOutlineIsDrawnOnTheLeftOfItsFirstColumn)
        {
            HeatMapView            view;
            MockDxuiTextRenderer   text;
            std::vector<uint16_t>  regions (kCount, 0);
            RECT                   cell    = {};
            float                  clipX   = 1.0e9f;
            bool                   isDrawn = false;



            for (uint32_t address = 0x2000; address < 0x4000; address++)
            {
                regions[address] = MemoryRegionKeys::kRegionAux;
            }

            Place (view);
            view.SetRanges  ({ { L"Hi-res page 1", 0x2000, 0x2000 } });
            view.SetLevels  ({}, {}, {});
            view.SetRegions (regions);
            view.ZoomAt ({ 300, 200 }, 40.0f);
            view.ScrollBy ((int) (view.GetCellRect (0x2000).top - view.GetMapRect().top));

            Paint (view, text);
            cell = view.GetCellRect (0x2000);

            for (const RecordedTextCall & call : text.Calls())
            {
                if (call.kind == RecordedTextKind::PushClipRect)
                {
                    clipX = call.x;
                }
                else if (call.kind == RecordedTextKind::FillRect && call.x == (float) (cell.left - HeatMapSections::kStreetPx) && call.width == (float) HeatMapSections::kStreetPx)
                {
                    isDrawn = isDrawn || clipX <= call.x;
                }
            }

            Assert::IsTrue (isDrawn, L"the left line is clipped away");
        }



        TEST_METHOD (RangesAreCutAtTheSectionStarts)
        {
            std::vector<HeatMapView::Band>  bands;



            bands = HeatMapSections::SplitAtSections ({ HeatMapView::Band { L"Mixed", 0xBF00, 0x0190 } }, false);
            Assert::AreEqual ((size_t) 3, bands.size());
            Assert::AreEqual ((int) 0xBF00, (int) bands[0].first);
            Assert::AreEqual ((int) 0x0100, bands[0].count);
            Assert::AreEqual ((int) 0xC000, (int) bands[1].first);
            Assert::AreEqual ((int) 0x0080, bands[1].count);
            Assert::AreEqual ((int) 0xC080, (int) bands[2].first);
            Assert::IsTrue   (bands[0].isSection && bands[2].isSection, L"each piece a section");

            bands = HeatMapSections::SplitAtSections ({ HeatMapView::Band { L"Text", 0x0400, 0x0400 } }, false);
            Assert::AreEqual ((size_t) 1, bands.size());
            Assert::IsTrue   (bands[0].isSection && bands[0].isTitled, L"a range no start is inside is boxed under the set's title");
            Assert::IsFalse  (HeatMapSections::SplitAtSections ({ HeatMapView::Band { L"Mixed", 0xBF00, 0x0190 } }, false)[0].isTitled, L"a cut piece is labeled by its region");
            Assert::AreEqual (std::wstring (L"Text  $0400-$07FF"), HeatMapSections::GetBandTitle (bands[0]));

            bands = HeatMapSections::SplitAtSections ({ HeatMapView::Band { {}, 0, HeatMapSections::kAddressCount } }, true, "Apple2eEnhanced");
            Assert::AreEqual ((int) 0xF800, (int) bands.back().first, L"the Monitor, a separate section");
            Assert::AreEqual ((int) 0x0800, bands.back().count);
            Assert::AreEqual ((int) 0xD000, (int) bands[bands.size() - 2].first);
            Assert::AreEqual ((int) 0x2800, bands[bands.size() - 2].count, L"Applesoft to the Monitor");

            bands = HeatMapSections::SplitAtSections ({ HeatMapView::Band { {}, 0, HeatMapSections::kAddressCount } }, true, "Apple2");
            Assert::AreEqual ((int) 0xE000, (int) bands[bands.size() - 2].first, L"Integer BASIC, a separate section on the original Apple ][");
            Assert::AreEqual ((int) 0xD000, (int) bands[bands.size() - 3].first);
        }



        TEST_METHOD (BlendMixesTheKindsAndGivesSelfModifyingCodeItsOwnColor)
        {
            HeatMapView::Palette  palette = MakePalette();



            Assert::AreEqual (kExecute,       HeatMapCells::GetColor (Mode::All,  255, 0,   255, palette),               L"without Blend, the hottest kind");
            Assert::AreEqual (kSelfModifying, HeatMapCells::GetColor (Mode::All,  255, 0,   255, palette, true));
            Assert::AreEqual (0xFFCDCAF4u,    HeatMapCells::GetColor (Mode::All,  0,   255, 255, palette, true),  L"read and written alike, half each");
            Assert::AreEqual (kExecute,       HeatMapCells::GetColor (Mode::Code, 255, 0,   255, palette, true),  L"Code shows the code alone");
            Assert::AreEqual (kWrite,         HeatMapCells::GetColor (Mode::Data, 255, 0,   255, palette, true),  L"Data shows the data alone");
            Assert::AreEqual (kCold,          HeatMapCells::GetColor (Mode::All,  0,   0,   0,   palette, true));
        }



        TEST_METHOD (BlendIsKeptInTheOptionsAndOffByDefault)
        {
            HeatMapOptions  options;



            Assert::IsFalse (options.blend);
            Assert::IsFalse (HeatMapOptions::FromText ("fade=10 view=all").blend);

            options.blend = true;

            Assert::IsTrue (options.ToText().find (" blend") != std::string::npos);
            Assert::IsTrue (HeatMapOptions::FromText (options.ToText()).blend);
        }



        TEST_METHOD (SelfModifyingCodeIsCalledOutInTheTipAndTheBlend)
        {
            HeatMapView           view;
            HeatMapOptions        options;
            std::vector<Byte>     execute (kCount, 0);
            std::vector<Byte>     write   (kCount, 0);



            Place (view);

            execute[0x0300] = 255;
            write[0x0300]   = 255;
            view.SetLevels (execute, {}, write);

            Assert::IsTrue (Contains (view.GetTipText (0x0300), L"\nSelf-modifying: run as code and written"));
            Assert::IsFalse (Contains (view.GetTipText (0x0301), L"Self-modifying"));

            options.blend = true;
            view.SetOptions (options);

            Assert::AreEqual (kSelfModifying, view.GetCellColor (0x0300));
        }



        TEST_METHOD (TheHeatMapsColorsAreInTheLegend)
        {
            using Meaning = ColorLegend::Meaning;

            ColorLegend::Palette  palette;
            std::vector<Meaning>  listed;



            palette.text       = DebuggerTextColors::Make (0xFF1E1E1E, 0xFFD4D4D4, 0xFF808080, 0);
            palette.pcMarker   = kPc;
            palette.breakpoint = kBreakpoint;

            for (const ColorLegend::Entry & entry : ColorLegend::GetEntries())
            {
                if (entry.pane == ColorLegend::Pane::HeatMap)
                {
                    listed.push_back (entry.meaning);
                }
            }

            Assert::IsTrue (std::vector<Meaning> { Meaning::HeatCode, Meaning::HeatRead, Meaning::HeatWrite, Meaning::HeatUnwritten,
                                                   Meaning::HeatSymbol, Meaning::HeatPc, Meaning::HeatStack, Meaning::HeatBreakpoint,
                                                   Meaning::HeatReadWatch, Meaning::HeatWriteWatch } == listed);

            Assert::AreEqual (kPc,                             ColorLegend::GetArgb (Meaning::HeatPc,            palette), L"the disassembly's PC yellow");
            Assert::AreEqual (kBreakpoint,                     ColorLegend::GetArgb (Meaning::HeatBreakpoint,    palette), L"the disassembly's breakpoint red");
            Assert::AreEqual (palette.text.heatStack,          ColorLegend::GetArgb (Meaning::HeatStack,         palette));
            Assert::AreEqual (palette.text.heatReadWatch,      ColorLegend::GetArgb (Meaning::HeatReadWatch,     palette));
            Assert::AreEqual (palette.text.heatWriteWatch,     ColorLegend::GetArgb (Meaning::HeatWriteWatch,    palette));
            Assert::AreEqual (palette.text.heatSelfModifying,  ColorLegend::GetArgb (Meaning::HeatSelfModifying, palette));
            Assert::AreEqual (std::wstring (L"PC"),            std::wstring (ColorLegend::GetText (Meaning::HeatPc)));
            Assert::AreEqual (std::wstring (L"Stack pointer"), std::wstring (ColorLegend::GetText (Meaning::HeatStack)));
        }
    };
}
