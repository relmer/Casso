#include "Pch.h"

#include "Ui/Settings/SscSettingsModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;




namespace SscSettingsModelTestNs
{
    static constexpr SscSetting  s_kAllSettings[] =
    {
        SscSetting::Mode,     SscSetting::BaudRate, SscSetting::DataFormat, SscSetting::StopBits,
        SscSetting::Parity,   SscSetting::CrDelay,  SscSetting::LineWidth,  SscSetting::LineFeed,
        SscSetting::Interrupts, SscSetting::ClearToSend,
    };




    ////////////////////////////////////////////////////////////////////////////
    //
    //  SscSettingsModelTests
    //
    //  The Serial card page's model against Apple's switch tables. The sweep
    //  applies every choice of every setting over a patterned set of switches
    //  and checks both that the choice reads back and that no switch outside
    //  the setting moved.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SscSettingsModelTests)
    {
    public:
        TEST_METHOD (DefaultSwitchesReadAsTheDefaultChoices)
        {
            SscSwitches  sw = SscSwitches::MakeDefault();



            Assert::AreEqual (0,  SscSettingsModel::GetChoiceIndex (SscSetting::Mode,        sw), L"communications");
            Assert::AreEqual (13, SscSettingsModel::GetChoiceIndex (SscSetting::BaudRate,    sw), L"9,600");
            Assert::AreEqual (0,  SscSettingsModel::GetChoiceIndex (SscSetting::DataFormat,  sw), L"8 data, 1 stop");
            Assert::AreEqual (0,  SscSettingsModel::GetChoiceIndex (SscSetting::Parity,      sw), L"none");
            Assert::AreEqual (0,  SscSettingsModel::GetChoiceIndex (SscSetting::LineFeed,    sw), L"no");
            Assert::AreEqual (0,  SscSettingsModel::GetChoiceIndex (SscSetting::Interrupts,  sw), L"off");
            Assert::AreEqual (0,  SscSettingsModel::GetChoiceIndex (SscSetting::ClearToSend, sw), L"normal");
        }


        TEST_METHOD (EveryChoiceReadsBackAndTouchesOnlyItsSwitches)
        {
            int  checked = 0;



            for (SscSetting setting : s_kAllSettings)
            {
                vector<wstring>  choices = SscSettingsModel::GetChoices (setting);

                Assert::IsFalse (choices.empty(), SscSettingsModel::GetLabel (setting).c_str());

                for (int c = 0; c < static_cast<int> (choices.size()); ++c)
                {
                    SscSwitches  before = MakePattern();
                    SscSwitches  after  = before;

                    SscSettingsModel::ApplyChoice (setting, c, after);

                    Assert::AreEqual (c, SscSettingsModel::GetChoiceIndex (setting, after),
                                      format (L"{}: {}", SscSettingsModel::GetLabel (setting), choices[c]).c_str());

                    for (SscSetting other : s_kAllSettings)
                    {
                        if (!SharesSwitches (setting, other))
                        {
                            Assert::AreEqual (SscSettingsModel::GetChoiceIndex (other, before),
                                              SscSettingsModel::GetChoiceIndex (other, after),
                                              format (L"{} disturbed {}", SscSettingsModel::GetLabel (setting),
                                                      SscSettingsModel::GetLabel (other)).c_str());
                        }
                    }

                    ++checked;
                }
            }

            Assert::IsTrue (checked > 0, L"the sweep checked something");
        }


        TEST_METHOD (BaudChoiceIsTheBaudCodeLessOne)
        {
            for (int c = 0; c < 15; ++c)
            {
                SscSwitches  sw;

                SscSettingsModel::ApplyChoice (SscSetting::BaudRate, c, sw);
                Assert::AreEqual (c + 1, sw.GetBaudCode());
            }
        }


        //  All four baud switches on, which Apple's tables list as undefined, is
        //  baud code 0: the 6551's external clock divided by 16, 115,200 baud.
        TEST_METHOD (AllBaudSwitchesOnIs115200)
        {
            SscSwitches  sw;



            for (int n = 1; n <= 4; ++n)
            {
                sw.SetOn (SscBank::Sw1, n, true);
            }

            Assert::AreEqual (15, SscSettingsModel::GetChoiceIndex (SscSetting::BaudRate, sw));
            Assert::AreEqual (0,  sw.GetBaudCode());
            Assert::IsTrue   (SscSettingsModel::GetChoices (SscSetting::BaudRate)[15].starts_with (L"115,200"));
        }


        TEST_METHOD (EveryModeHasANote)
        {
            SscSwitches  sw = SscSwitches::MakeDefault();



            for (int c = 0; c < 4; ++c)
            {
                SscSettingsModel::ApplyChoice (SscSetting::Mode, c, sw);
                Assert::IsFalse (SscSettingsModel::GetNote (SscSetting::Mode, sw).empty(),
                                 SscSettingsModel::GetChoices (SscSetting::Mode)[c].c_str());
            }

            Assert::IsTrue (SscSettingsModel::GetNote (SscSetting::BaudRate, sw).empty(), L"no note for the baud rate");
        }


        TEST_METHOD (LineFeedAndInterruptsHaveInfoTips)
        {
            Assert::IsFalse (SscSettingsModel::GetInfoTip (SscSetting::LineFeed).empty());
            Assert::IsFalse (SscSettingsModel::GetInfoTip (SscSetting::Interrupts).empty());
            Assert::IsTrue  (SscSettingsModel::GetInfoTip (SscSetting::BaudRate).empty(), L"no info tip for the baud rate");
        }


        //  Every switch has a label in every mode, with one check mark, on the
        //  line it reports.
        TEST_METHOD (EverySwitchHasATipInEveryMode)
        {
            SscSwitches  sw = SscSwitches::MakeDefault();



            for (int c = 0; c < 4; ++c)
            {
                SscSettingsModel::ApplyChoice (SscSetting::Mode, c, sw);

                for (int i = 0; i < 2 * SscSwitches::kSwitchesPerBank; ++i)
                {
                    SscBank                      bank  = (i < SscSwitches::kSwitchesPerBank) ? SscBank::Sw1 : SscBank::Sw2;
                    SscSettingsModel::SwitchTip  tip   = SscSettingsModel::GetSwitchTip (sw, bank, i % SscSwitches::kSwitchesPerBank + 1);
                    size_t                       check = tip.text.find (s_kpszCheckMark);

                    Assert::IsTrue   (check != wstring::npos, tip.text.c_str());
                    Assert::IsTrue   (tip.text.find (s_kpszCheckMark, check + 1) == wstring::npos, tip.text.c_str());
                    Assert::AreEqual ((ptrdiff_t) tip.currentLine, count (tip.text.begin(), tip.text.begin() + check, L'\n'), tip.text.c_str());
                }
            }
        }


        //  Any switch of a group has the group's label.
        TEST_METHOD (AGroupsTipListsEveryChoice)
        {
            SscSwitches  sw   = SscSwitches::MakeDefault();
            wstring      baud = SscSettingsModel::GetSwitchTip (sw, SscBank::Sw1, 1).text;



            Assert::IsTrue   (baud.starts_with (L"SW1-1 - SW1-4: Baud rate\n\t1\t2\t3\t4\t\n\tOn\tOn\tOn\tOff\t50\n"), baud.c_str());
            Assert::IsTrue   (baud.find (L"\n\x2713\tOff\tOff\tOff\tOn\t9,600\n") != wstring::npos, baud.c_str());
            Assert::IsTrue   (baud.ends_with (L"\n\tOn\tOn\tOn\tOn\t115,200"), baud.c_str());
            Assert::AreEqual (baud, SscSettingsModel::GetSwitchTip (sw, SscBank::Sw1, 4).text);

            Assert::AreEqual (wstring (L"SW2-3 - SW2-4: Parity\n\t3\t4\t\n\x2713\tAny\tOn\tNone\n\tOn\tOff\tOdd\n\tOff\tOff\tEven"),
                              SscSettingsModel::GetSwitchTip (sw, SscBank::Sw2, 4).text);
        }


        //  Clear to send has a switch in each bank; positions outside its choices
        //  are listed as Custom.
        TEST_METHOD (PositionsNoChoiceHasAreCustom)
        {
            SscSwitches  sw = SscSwitches::MakeDefault();



            Assert::AreEqual (wstring (L"SW1-7, SW2-7: Clear to send\n\tSW1-7\tSW2-7\t\n\x2713\tOn\tOff\tNormal (pin 4 or 20)\n\tOff\tOn\tSecondary (pin 19)"),
                              SscSettingsModel::GetSwitchTip (sw, SscBank::Sw2, 7).text);

            sw.SetOn (SscBank::Sw2, 7, true);
            Assert::IsTrue (SscSettingsModel::GetSwitchTip (sw, SscBank::Sw1, 7).text.ends_with (L"\tSecondary (pin 19)\n\x2713\tOn\tOn\tCustom"));
        }


        //  SW2-2 to SW2-4 select other settings in the printer modes.
        TEST_METHOD (ASwitchsTipFollowsTheMode)
        {
            SscSwitches  sw = SscSwitches::MakeDefault();



            Assert::AreEqual (wstring (L"SW2-1: Stop bits\n\x2713\tOn\t1\n\tOff\t2"),              SscSettingsModel::GetSwitchTip (sw, SscBank::Sw2, 1).text);
            Assert::AreEqual (wstring (L"SW2-2: Data bits\n\x2713\tOn\t8\n\tOff\t7"),              SscSettingsModel::GetSwitchTip (sw, SscBank::Sw2, 2).text);
            Assert::AreEqual (wstring (L"SW2-6: Interrupts\n\x2713\tOff\tBlocked\n\tOn\tAllowed"), SscSettingsModel::GetSwitchTip (sw, SscBank::Sw2, 6).text);

            SscSettingsModel::ApplyChoice (SscSetting::Mode, 1, sw);

            Assert::AreEqual (wstring (L"SW2-2: Delay after CR\n\tOff\tNone\n\x2713\tOn\t1/4 second"), SscSettingsModel::GetSwitchTip (sw, SscBank::Sw2, 2).text);
            Assert::IsTrue   (SscSettingsModel::GetSwitchTip (sw, SscBank::Sw2, 3).text.starts_with (L"SW2-3 - SW2-4: Line width\n"));
        }


        TEST_METHOD (ModeChangesTheSettingsOffered)
        {
            vector<SscSetting>  comm    = SscSettingsModel::GetSettings (SscMode::Communications);
            vector<SscSetting>  printer = SscSettingsModel::GetSettings (SscMode::Printer);
            vector<SscSetting>  sicP8   = SscSettingsModel::GetSettings (SscMode::SicP8);



            Assert::IsTrue (find (comm.begin(),    comm.end(),    SscSetting::Parity)    != comm.end());
            Assert::IsTrue (find (comm.begin(),    comm.end(),    SscSetting::LineWidth) == comm.end());
            Assert::IsTrue (find (printer.begin(), printer.end(), SscSetting::LineWidth) != printer.end());
            Assert::IsTrue (find (printer.begin(), printer.end(), SscSetting::Parity)    == printer.end());
            Assert::IsTrue (printer == sicP8, L"the SIC emulations use the printer switch table");
        }


        TEST_METHOD (ReadoutListsEveryPosition)
        {
            SscSwitches  sw = SscSwitches::MakeDefault();



            Assert::AreEqual (wstring (L"SW1: OFF OFF OFF ON ON ON ON"), SscSettingsModel::GetReadout (sw, SscBank::Sw1));
            Assert::AreEqual (wstring (L"SW2: ON ON OFF ON OFF OFF OFF"), SscSettingsModel::GetReadout (sw, SscBank::Sw2));
        }

    private:
        //  Alternating positions, so a setting that writes a neighbor's switch
        //  changes something the check can see.
        static SscSwitches MakePattern()
        {
            SscSwitches  sw;



            for (int n = 1; n <= SscSwitches::kSwitchesPerBank; ++n)
            {
                sw.SetOn (SscBank::Sw1, n, (n % 2) == 0);
                sw.SetOn (SscBank::Sw2, n, (n % 2) == 1);
            }

            return sw;
        }

        //  Settings that read the same switches in different modes (data
        //  format and stop bits, parity and line width, data format and the
        //  carriage-return delay) legitimately move each other.
        static bool SharesSwitches (SscSetting a, SscSetting b)
        {
            static const vector<pair<SscSetting, SscSetting>>  kShared =
            {
                { SscSetting::DataFormat, SscSetting::StopBits },
                { SscSetting::DataFormat, SscSetting::CrDelay  },
                { SscSetting::Parity,     SscSetting::LineWidth },
            };
            bool  shared = (a == b);



            for (const auto & pairing : kShared)
            {
                shared = shared || (pairing.first == a && pairing.second == b)
                                || (pairing.first == b && pairing.second == a);
            }

            return shared;
        }
    };
}
