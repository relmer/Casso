#include "Pch.h"

#include "Apple3TestFixture.h"
#include "Devices/Via6522.h"
#include "Machines/Apple3/Apple3CharacterSet.h"
#include "Machines/Apple3/Apple3Screen.h"
#include "Machines/Apple3/Apple3SystemVias.h"
#include "Machines/Apple3/Apple3Video.h"
#include "Shell/ClipboardManager.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3VideoTests
//
//  The display switches and the mode they select, video enable, the
//  vertical blanking signal on the E VIA, the character download at the
//  start of vertical blanking, and the flash phase.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3VideoTests)
{
public:

    struct Rig : Apple3TestFixture
    {
        std::array<Byte, 0x2000>  ram = {};
        Apple3CharacterSet        characterSet;
        Apple3SystemVias          systemVias;
        Apple3Video               video;
        Apple3Screen              screen;

        Rig()
            : systemVias (mmu),
              video      (characterSet)
        {
            video.AttachVias      (&systemVias);
            video.SetSystemReader ([this] (Word address) { return ram[address]; });
        }

        void RunFrame()
        {
            video.OnBeamLine (0);
            video.OnBeamLine (Apple3Video::kDisplayedLines);
        }
    };


    TEST_METHOD (Switches_SetOnTheOddAddressAndClearOnTheEven)
    {
        auto  rig = std::make_unique<Rig>();



        rig->video.HandleSwitch (0xC051);
        rig->video.HandleSwitch (0xC053);
        rig->video.HandleSwitch (0xC055);
        rig->video.HandleSwitch (0xC057);
        rig->video.HandleSwitch (0xC0D9);

        Assert::IsTrue (rig->video.IsColor() && rig->video.Is80Columns() && rig->video.IsPage2() && rig->video.IsGraphics());
        Assert::IsTrue (rig->video.IsSmoothScroll());

        rig->video.HandleSwitch (0xC050);
        rig->video.HandleSwitch (0xC056);

        Assert::IsFalse (rig->video.IsColor());
        Assert::IsFalse (rig->video.IsGraphics());
    }


    TEST_METHOD (Mode_FollowsThe40And80AndColorSwitches)
    {
        auto  rig = std::make_unique<Rig>();



        Assert::AreEqual ("apple3-text40", rig->video.GetMode()->GetModeName());

        rig->video.HandleSwitch (0xC051);
        Assert::AreEqual ("apple3-text40-color", rig->video.GetMode()->GetModeName());

        rig->video.HandleSwitch (0xC053);
        Assert::AreEqual ("apple3-text80", rig->video.GetMode()->GetModeName());

        rig->video.HandleSwitch (0xC057);
        Assert::AreEqual ("apple3-color140", rig->video.GetMode()->GetModeName());

        rig->video.HandleSwitch (0xC050);
        Assert::AreEqual ("apple3-hires560", rig->video.GetMode()->GetModeName());

        rig->video.HandleSwitch (0xC052);
        Assert::AreEqual ("apple3-hires", rig->video.GetMode()->GetModeName());

        rig->video.HandleSwitch (0xC051);
        Assert::AreEqual ("apple3-hires-color", rig->video.GetMode()->GetModeName());
    }


    //  Under the Apple II lockout the switches act as an Apple II's, and the
    //  text mode is black and white 40-column text whatever they are.
    TEST_METHOD (Lockout_SwitchesActAsAnApple2s)
    {
        auto  rig = std::make_unique<Rig>();



        rig->systemVias.Write (0xFFE3, 0x4F);
        rig->systemVias.Write (0xFFEF, 0x00);
        Assert::IsTrue (rig->video.IsEmulationMode());

        rig->video.HandleSwitch (0xC051);
        Assert::IsTrue   (rig->video.IsApple2Text(), L"$C051 is TEXT");
        Assert::AreEqual ("apple3-text40", rig->video.GetMode()->GetModeName(), L"no color text");

        rig->video.HandleSwitch (0xC053);
        Assert::IsTrue   (rig->video.IsApple2Mixed(), L"$C053 is MIXED");
        Assert::AreEqual ("apple3-text40", rig->video.GetMode()->GetModeName(), L"no 80-column text");

        rig->video.HandleSwitch (0xC057);
        Assert::IsTrue (rig->video.IsApple2HiRes(), L"$C057 is HIRES");

        rig->video.HandleSwitch (0xC050);
        Assert::IsFalse (rig->video.IsApple2Text(), L"$C050 is GRAPHICS");

        rig->systemVias.Reset();
        Assert::IsFalse (rig->video.IsEmulationMode(), L"a reset of the VIAs ends the lockout");
    }


    TEST_METHOD (Download_SwitchesReachTheCharacterSet)
    {
        auto  rig = std::make_unique<Rig>();



        rig->video.HandleSwitch (Apple3CharacterSet::kDownloadOn);
        Assert::IsTrue (rig->characterSet.IsDownloadEnabled());

        rig->video.HandleSwitch (Apple3CharacterSet::kDownloadOff);
        Assert::IsFalse (rig->characterSet.IsDownloadEnabled());
    }


    TEST_METHOD (VerticalBlank_RunsTheDownloadOncePerFrame)
    {
        auto  rig = std::make_unique<Rig>();



        rig->ram[Apple3CharacterSet::GetCodeAddress (0, 0)] = 0x41;
        rig->ram[Apple3CharacterSet::GetDotsAddress (0, 0)] = 0x5A;
        rig->video.HandleSwitch (Apple3CharacterSet::kDownloadOn);

        rig->video.OnBeamLine (100);
        Assert::AreNotEqual ((Byte) 0x5A, rig->characterSet.GetGlyphRow (0x41, 0));

        rig->video.OnBeamLine (Apple3Video::kDisplayedLines);
        Assert::AreEqual ((Byte) 0x5A, rig->characterSet.GetGlyphRow (0x41, 0));
    }


    TEST_METHOD (VerticalBlank_DrivesTheEViaCb1AndCb2)
    {
        auto  rig = std::make_unique<Rig>();
        Byte  pcr = (Byte) (Via6522::kC2InRisingIndependent << Via6522::kPcrCb2Shift);



        rig->systemVias.GetE().WriteRegister (Via6522::kRegPcr, pcr);
        rig->video.OnBeamLine (0);
        rig->systemVias.GetE().SetCb1 (false);
        rig->systemVias.GetE().SetCb2 (false);
        rig->systemVias.GetE().WriteRegister (Via6522::kRegIfr, 0x7F);

        rig->video.OnBeamLine (Apple3Video::kDisplayedLines);
        Assert::IsTrue (rig->video.IsVerticalBlank());
        Assert::AreEqual ((int) Via6522::kIrqCb2, (int) (rig->systemVias.GetE().GetIfr() & Via6522::kIrqCb2), L"CB2 rises at the start");

        rig->video.OnBeamLine (0);
        Assert::AreEqual ((int) Via6522::kIrqCb1, (int) (rig->systemVias.GetE().GetIfr() & Via6522::kIrqCb1), L"CB1 falls at the end");
    }


    TEST_METHOD (Flash_ChangesPhaseEvery15Frames)
    {
        auto  rig = std::make_unique<Rig>();



        for (uint32_t frame = 1; frame < Apple3Video::kFlashFrames; frame++)
        {
            rig->RunFrame();
        }

        Assert::IsFalse (rig->video.IsFlashOn());

        rig->RunFrame();
        Assert::IsTrue (rig->video.IsFlashOn());
    }


    TEST_METHOD (Render_IsBlackWithTheVideoOff_AndTheTextModeWithItOn)
    {
        auto  rig = std::make_unique<Rig>();



        rig->ram[0x0400] = 0x00;

        rig->video.Render (rig->screen);
        Assert::AreEqual (Apple3Screen::kBlack, rig->screen.Get (0, 0));

        rig->video.SetScreenOn (true);
        rig->video.Render (rig->screen);
        Assert::AreEqual (Apple3Screen::kWhite, rig->screen.Get (0, 0), L"An inverse blank cell is lit");
    }


    //  A game changes the mode partway down the screen, to have text above
    //  its picture.
    TEST_METHOD (Render_DrawsEachLineWithItsSettings)
    {
        static constexpr uint32_t  kSplitLine = 24;

        auto                       rig        = std::make_unique<Rig>();
        std::vector<Byte>          graphics   (0xA000);
        uint32_t                   before     = 0;



        rig->video.SetGraphicsReader ([&graphics] (Word address) { return graphics[address]; });
        rig->video.SetScreenOn (true);
        before = rig->video.GetFrameSignature();

        for (int frame = 0; frame < 2; frame++)
        {
            rig->video.HandleSwitch (0xC056);
            rig->video.OnBeamLine (0);
            rig->video.OnBeamLine (kSplitLine);
            rig->video.HandleSwitch (0xC057);
            rig->video.OnBeamLine (Apple3Video::kDisplayedLines);
        }

        rig->video.Render (rig->screen);

        Assert::IsTrue      (rig->video.IsSplit());
        Assert::AreEqual    (Apple3Screen::kWhite, rig->screen.Get (0, kSplitLine - 1), L"An inverse blank cell is lit");
        Assert::AreEqual    (Apple3Screen::kBlack, rig->screen.Get (0, kSplitLine),     L"The picture is blank");
        Assert::AreNotEqual (before, rig->video.GetFrameSignature());

        rig->video.HandleSwitch (0xC056);
        rig->RunFrame();
        rig->video.Render (rig->screen);

        Assert::IsFalse  (rig->video.IsSplit());
        Assert::AreEqual (Apple3Screen::kWhite, rig->screen.Get (0, kSplitLine));
    }


    //  SOS displays a message in the top four rows this way.
    TEST_METHOD (Render_ScreenOffDuringAFrame_IsBlackBelow)
    {
        static constexpr uint32_t  kSplitLine = 32;

        auto                       rig        = std::make_unique<Rig>();



        for (int frame = 0; frame < 2; frame++)
        {
            rig->video.SetScreenOn (true);
            rig->video.OnBeamLine (0);
            rig->video.OnBeamLine (kSplitLine);
            rig->video.SetScreenOn (false);
            rig->video.OnBeamLine (Apple3Video::kDisplayedLines);
        }

        rig->video.Render (rig->screen);

        Assert::AreEqual (Apple3Screen::kWhite, rig->screen.Get (0, kSplitLine - 1), L"An inverse blank cell is lit");
        Assert::AreEqual (Apple3Screen::kBlack, rig->screen.Get (0, kSplitLine));
    }


    TEST_METHOD (SmoothScroll_ChangedDuringAFrame_IsForTheLinesBelow)
    {
        static constexpr uint32_t  kSplitLine = 96;

        auto                       rig        = std::make_unique<Rig>();
        int                        scroll     = 0;



        rig->video.SetScrollSource ([&scroll] () { return scroll; });
        rig->video.SetScreenOn (true);
        rig->video.HandleSwitch (Apple3Video::kSmoothScrollOn);

        rig->video.OnBeamLine (0);
        rig->video.OnBeamLine (kSplitLine);
        rig->video.OnScrollChanging();
        scroll = 3;
        rig->video.OnBeamLine (Apple3Video::kDisplayedLines);

        Assert::IsTrue (rig->video.IsSplit());

        rig->RunFrame();

        Assert::IsFalse (rig->video.IsSplit());
    }


    //  The renderer redraws when the signature changes, so it must change
    //  with a switch, a displayed byte, the flash phase and a graphics byte
    //  above the pages the bus watches, and with nothing else.
    TEST_METHOD (FrameSignature_ChangesWithThePictureOnly)
    {
        auto                     rig        = std::make_unique<Rig>();
        std::vector<Byte>        graphics   (0xA000);
        uint32_t                 before     = 0;
        static constexpr Word    kHole      = 0x0478;
        static constexpr Word    kPage2     = 0x9000;
        static constexpr Word    kMonoPage2 = 0x5000;



        rig->video.SetGraphicsReader ([&graphics] (Word address) { return graphics[address]; });
        rig->video.SetScreenOn (true);

        before = rig->video.GetFrameSignature();
        Assert::AreEqual (before, rig->video.GetFrameSignature(), L"the same picture");

        rig->ram[kHole] = 1;
        graphics[kPage2] = 1;
        Assert::AreEqual (before, rig->video.GetFrameSignature(), L"bytes that aren't displayed");

        rig->ram[0x0400] = 1;
        Assert::AreNotEqual (before, rig->video.GetFrameSignature(), L"a displayed character");

        before = rig->video.GetFrameSignature();
        rig->video.HandleSwitch (0xC053);
        Assert::AreNotEqual (before, rig->video.GetFrameSignature(), L"80 columns");

        rig->video.HandleSwitch (0xC057);
        rig->video.HandleSwitch (0xC055);
        before           = rig->video.GetFrameSignature();
        graphics[kPage2] = 2;
        Assert::AreNotEqual (before, rig->video.GetFrameSignature(), L"graphics page 2");

        rig->video.HandleSwitch (0xC050);
        rig->video.HandleSwitch (0xC052);
        before           = rig->video.GetFrameSignature();
        graphics[kPage2] = 3;
        Assert::AreEqual (before, rig->video.GetFrameSignature(), L"page 2 of a 16K picture");

        graphics[kMonoPage2] = 1;
        Assert::AreNotEqual (before, rig->video.GetFrameSignature(), L"page 2 of an 8K picture");

        before = rig->video.GetFrameSignature();

        for (uint32_t frame = 0; frame < Apple3Video::kFlashFrames; frame++)
        {
            rig->RunFrame();
        }

        Assert::AreNotEqual (before, rig->video.GetFrameSignature(), L"the flash phase");
    }


    //  Edit > Copy text: 80 columns alternate between the two text pages,
    //  and the lockout's bytes are an Apple II's.
    TEST_METHOD (ScreenText_ReadsBothPagesInEightyColumns)
    {
        auto          rig  = std::make_unique<Rig>();
        std::wstring  text;



        rig->ram.fill (0xA0);
        rig->ram[0x0400] = 0xC8;    // H
        rig->ram[0x0800] = 0xE9;    // i
        rig->ram[0x0401] = 0x21;    // inverse !
        rig->ram[0x0801] = 0x85;    // a character software drew

        text = ClipboardManager::BuildApple3ScreenText (rig->video);
        Assert::AreEqual (std::wstring (L"H!"), text.substr (0, text.find (L"\r\n")), L"40 columns");

        rig->video.HandleSwitch (0xC053);
        text = ClipboardManager::BuildApple3ScreenText (rig->video);
        Assert::AreEqual (std::wstring (L"Hi!"), text.substr (0, text.find (L"\r\n")), L"80 columns");

        rig->video.HandleSwitch (0xC055);
        text = ClipboardManager::BuildApple3ScreenText (rig->video);
        Assert::AreEqual (std::wstring (L"iH !"), text.substr (0, text.find (L"\r\n")), L"80 columns, page 2 first");
    }


    TEST_METHOD (ScreenText_UnderTheLockoutIsAnApple2s)
    {
        auto          rig  = std::make_unique<Rig>();
        std::wstring  text;



        rig->ram.fill (0xA0);
        rig->ram[0x0400] = 0x08;    // inverse H
        rig->ram[0x0401] = 0x49;    // flashing I
        rig->systemVias.Write (0xFFE3, 0x4F);
        rig->systemVias.Write (0xFFEF, 0x00);
        rig->video.HandleSwitch (0xC053);

        text = ClipboardManager::BuildApple3ScreenText (rig->video);
        Assert::AreEqual (std::wstring (L"HI"), text.substr (0, text.find (L"\r\n")));
    }
};
