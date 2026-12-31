#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiKeyMapEveryChordTextTests
//
//  A command bound to more than one chord shows the first of them in its menu
//  row and tooltip, in table order. Every chord runs the command.
//
////////////////////////////////////////////////////////////////////////////////

namespace DxuiKeyMapEveryChordText
{
    static constexpr int            kEveryChordStepBack = 301;
    static constexpr int            kEveryChordPause    = 302;
    static constexpr int            kEveryChordRun      = 303;
    static constexpr DxuiKeyStroke  kEveryChordCtrlR    = { 'R', true, false, false };



    static const DxuiKeyChord  s_kEveryChordTable[] =
    {
        { VK_F5,     false, false, false, kEveryChordRun                         },
        { VK_CANCEL, true,  false, false, kEveryChordPause                       },
        { VK_F5,     false, false, true,  kEveryChordPause                       },
        { VK_F11,    false, true,  false, kEveryChordStepBack                    },
        { VK_F11,    false, false, false, kEveryChordStepBack, kEveryChordCtrlR  },
    };





    TEST_CLASS (DxuiKeyMapEveryChordTextTests)
    {
    public:

        TEST_METHOD (TwoChordsShowTheFirst_AndBothMatch)
        {
            DxuiKeyMap  map (L"Test", s_kEveryChordTable);
            int         id = 0;



            Assert::AreEqual (std::wstring (L"Alt+F11"), map.GetChordText (kEveryChordStepBack));

            Assert::IsTrue   (map.Match ({ VK_F11, false, true, false }, std::nullopt, id) == DxuiKeyMatch::Command);
            Assert::AreEqual (kEveryChordStepBack, id);

            id = 0;
            Assert::IsTrue   (map.Match ({ VK_F11, false, false, false }, kEveryChordCtrlR, id) == DxuiKeyMatch::Command);
            Assert::AreEqual (kEveryChordStepBack, id);
        }


        TEST_METHOD (CtrlBreakIsWrittenAsBreak)
        {
            DxuiKeyMap  map (L"Test", s_kEveryChordTable);



            Assert::AreEqual (std::wstring (L"Ctrl+Break"), map.GetChordText (kEveryChordPause));
        }


        TEST_METHOD (OneChordShowsItAlone)
        {
            DxuiKeyMap  map (L"Test", s_kEveryChordTable);



            Assert::AreEqual (std::wstring (L"F5"), map.GetChordText (kEveryChordRun));
        }
    };
}
