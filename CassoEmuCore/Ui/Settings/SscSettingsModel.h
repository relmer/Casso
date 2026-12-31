#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/SscSwitches.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SscSetting
//
//  The settings the Super Serial Card's switches select, as the Serial card
//  page in Settings offers them.
//
////////////////////////////////////////////////////////////////////////////////

enum class SscSetting
{
    Mode,
    BaudRate,
    DataFormat,         // communications mode: data bits and stop bits
    StopBits,           // printer modes
    Parity,             // communications mode
    CrDelay,            // printer modes
    LineWidth,          // printer modes: line width and the Apple's screen
    LineFeed,
    Interrupts,
    ClearToSend,
};





////////////////////////////////////////////////////////////////////////////////
//
//  SscSettingsModel
//
//  The Serial card page's model, from the switch tables on Apple's SSC
//  Reference Card and in its Installation and Operating Manual: which
//  settings each mode offers, the choices for each, and the switch positions
//  each choice sets.
//
//  A setting writes only its own switches, so changing one never disturbs
//  another. A combination of switches no choice produces has no choice
//  index, and the page lists it as Custom. The all-ON baud setting, which
//  Apple's tables list as undefined, is offered as 115,200 baud: it selects
//  the 6551's external clock divided by 16.
//
////////////////////////////////////////////////////////////////////////////////

class SscSettingsModel
{
public:
    static constexpr int  kMaxSwitches = 4;
    static constexpr int  kMaxChoices  = 16;
    static constexpr int  kCustom      = -1;

    // A switch a setting writes. In a choice, `on` is 1 for ON, 0 for OFF, and
    // -1 for a switch the choice does not change.
    struct SwitchRef
    {
        SscBank  bank;
        int      number;
    };

    struct ChoiceDef
    {
        const wchar_t *  label;
        signed char      on[kMaxSwitches];
    };

    struct SettingDef
    {
        SscSetting       setting;
        const wchar_t *  label;
        int              switchCount;
        SwitchRef        switches[kMaxSwitches];
        int              choiceCount;
        ChoiceDef        choices[kMaxChoices];
    };

    static vector<SscSetting>  GetSettings    (SscMode mode);
    static wstring             GetLabel       (SscSetting setting);
    static vector<wstring>     GetChoices     (SscSetting setting);

    // The choice the switches select, or kCustom.
    static int                 GetChoiceIndex (SscSetting setting, const SscSwitches & switches);

    // Sets the switches `choice` selects. Out-of-range choices change nothing.
    static void                ApplyChoice    (SscSetting setting, int choice, SscSwitches & switches);

    // "SW1: OFF OFF OFF ON ON ON ON", one line per bank.
    static wstring             GetReadout     (const SscSwitches & switches, SscBank bank);

    // The explanation under a setting for the choice the switches
    // select; empty for a setting that has none.
    static wstring             GetNote        (SscSetting setting, const SscSwitches & switches);

    // The text of the info tip after a setting's label; empty for a setting
    // that has none.
    static wstring             GetInfoTip     (SscSetting setting);

    // The setting a switch selects in the current mode: "Baud rate".
    static wstring             GetSwitchLabel (const SscSwitches & switches, SscBank bank, int number);

    // A switch's hover label, the same for every switch of a group: the
    // switches and their setting, then a table of the choices, each with its
    // switch positions, tab-separated. The current choice has a check mark,
    // and is line `currentLine` from the top.
    struct SwitchTip
    {
        wstring  text;
        int      currentLine = 0;
    };

    static SwitchTip           GetSwitchTip   (const SscSwitches & switches, SscBank bank, int number);

    // Whether two switches select the same setting in the current mode.
    static bool                IsSameGroup    (const SscSwitches & switches, SscBank bankA, int numberA, SscBank bankB, int numberB);

    // Whether a setting is a switch that is off or on, shown as a toggle
    // whose on state is its second choice.
    static bool                IsOnOff        (SscSetting setting);

private:
    static const SettingDef *  FindSetting    (SscSetting setting);
    static const SettingDef *  FindSwitch     (SscMode mode, SscBank bank, int number);
    static wstring             GetSwitchId    (SscBank bank, int number);
    static wstring             MakeTipRow     (bool isCurrent, const vector<wstring> & positions, const wstring & label);
};
