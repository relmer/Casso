#include "Pch.h"

#include "CassoExplorer/Model/LinkBootstrapChoices.h"





static constexpr const char *  s_kPortNames[] = { "superSerialCard", "appleIIcSerial", "cassette", "appleIIgsModem" };
static constexpr const char *  s_kOsNames[]   = { "none", "dos33", "prodos" };





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapChoices::ToJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue LinkBootstrapChoices::ToJson() const
{
    std::vector<std::pair<std::string, JsonValue>>  fields;



    fields.emplace_back ("port",    JsonValue (std::string (s_kPortNames[(size_t) port])));
    fields.emplace_back ("slot",    JsonValue ((double) slot));
    fields.emplace_back ("iicPort", JsonValue ((double) iicPort));
    fields.emplace_back ("os",      JsonValue (std::string (s_kOsNames[(size_t) os])));

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapChoices::TryFromJson
//
//  A field that is missing or out of range takes its default.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkBootstrapChoices::TryFromJson (const JsonValue & value, LinkBootstrapChoices & outChoices)
{
    std::string  text;
    int          number = 0;



    outChoices = LinkBootstrapChoices();

    if (value.GetType() != JsonType::Object)
    {
        return false;
    }

    if (value.HasString ("port", text))
    {
        for (size_t index = 0; index < std::size (s_kPortNames); index++)
        {
            outChoices.port = (text == s_kPortNames[index]) ? (Port) index : outChoices.port;
        }
    }

    if (value.HasString ("os", text))
    {
        for (size_t index = 0; index < std::size (s_kOsNames); index++)
        {
            outChoices.os = (text == s_kOsNames[index]) ? (Os) index : outChoices.os;
        }
    }

    if (value.HasInt ("slot", number) && number >= kMinSlot && number <= kMaxSlot)
    {
        outChoices.slot = number;
    }

    if (value.HasInt ("iicPort", number) && (number == 1 || number == 2))
    {
        outChoices.iicPort = number;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapSteps::BuildPort1Pokes
//
//  Port 1 is set to 9,600 baud with the keyboard's input taken from it, and
//  the input hook is pointed at the port's firmware, where DOS 3.3 and
//  ProDOS each keep their copy of it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkBootstrapSteps::BuildPort1Pokes (LinkBootstrapChoices::Os os)
{
    static constexpr const wchar_t *  s_kpszSetup = L"POKE 1913,65 : POKE 49306,11 : POKE 49307,30";



    switch (os)
    {
        case LinkBootstrapChoices::Os::Dos33:   return std::format (L"{} : POKE 43605,5 : POKE 43606,193", s_kpszSetup);
        case LinkBootstrapChoices::Os::ProDos:  return std::format (L"{} : POKE 48690,5 : POKE 48691,193", s_kpszSetup);
        case LinkBootstrapChoices::Os::None:    break;
    }

    return std::format (L"{} : POKE 56,5 : POKE 57,193", s_kpszSetup);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapSteps::Build
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkBootstrapSteps::Step> LinkBootstrapSteps::Build (const LinkBootstrapChoices & choices, const Cassette & cassette)
{
    std::vector<Step>  steps;
    std::wstring       finish = MakeSerialFinish();



    if (choices.port == LinkBootstrapChoices::Port::Cassette || cassette.cassetteLink)
    {
        steps.push_back ({ cassette.cassetteLink
                               ? L"Connect this PC's sound output to the cassette input of the ][+ or //e, and the Apple's cassette output to this PC's sound input. Turn the volume up most of the way."
                               : L"Connect this PC's sound output to the cassette input of the ][+ or //e. Turn the volume up most of the way.",
                           L"" });
        steps.push_back ({ kpszAtPrompt, L"CALL -151" });
        steps.push_back ({ L"At the * prompt, type this and press Return:", cassette.readCommand });
        steps.push_back ({ std::format (L"Choose Bootstrap. The audio takes about {} seconds.", cassette.seconds), L"" });
        return steps;
    }

    if (choices.port == LinkBootstrapChoices::Port::AppleIIcSerial && choices.iicPort == 1)
    {
        if (choices.os == LinkBootstrapChoices::Os::None)
        {
            steps.push_back ({ L"Turn the Apple off, then on with no disk in the drive, and press Ctrl+Reset.", L"" });
        }

        steps.push_back ({ kpszAtPrompt, L"IN#1" });
        steps.push_back ({ kpszThenType, BuildPort1Pokes (choices.os) });
        steps.push_back ({ finish, L"" });
        return steps;
    }

    steps.push_back ({ kpszAtPrompt, std::format (L"IN#{}", GetSerialSlot (choices)) });
    steps.push_back ({ kpszCtrlA, L"14B" });
    steps.push_back ({ finish, L"" });

    return steps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapSteps::GetSerialSlot
//
//  The number IN# takes: port 2 on a //c and on a IIgs, whose modem port is
//  port 2, else the Super Serial Card's slot.
//
////////////////////////////////////////////////////////////////////////////////

int LinkBootstrapSteps::GetSerialSlot (const LinkBootstrapChoices & choices)
{
    bool  isPort2 = choices.port == LinkBootstrapChoices::Port::AppleIIcSerial
                 || choices.port == LinkBootstrapChoices::Port::AppleIIgsModem;



    return isPort2 ? LinkBootstrapChoices::kDefaultIIcPort : choices.slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapSteps::MakeSerialFinish
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkBootstrapSteps::MakeSerialFinish()
{
    return std::format (L"Choose Bootstrap. The loader is typed into the Apple, which takes about {} seconds.", kSerialSeconds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapSteps::BuildForModem
//
//  The Apple's serial input is selected and set to the modem's speed, the
//  terminal mode sends the dial command to the modem, and the terminal
//  mode ends once the modem connects. A //c uses port 2. The typed loader
//  sets the Apple's serial port to kModemBaud, so no other speed works.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkBootstrapSteps::Step> LinkBootstrapSteps::BuildForModem (const LinkBootstrapChoices & choices, DWORD baud, const std::wstring & address, uint16_t port)
{
    std::vector<Step>  steps;
    int                slot = GetSerialSlot (choices);



    if (baud != kModemBaud)
    {
        return steps;
    }

    steps.push_back ({ kpszAtPrompt, std::format (L"IN#{}", slot) });
    steps.push_back ({ kpszCtrlA,    L"14B" });
    steps.push_back ({ kpszCtrlA,    L"T" });
    steps.push_back ({ kpszDial,     std::vformat (kpszDialCmd, std::make_wformat_args (address, port)) });
    steps.push_back ({ kpszCtrlA,    L"Q" });
    steps.push_back ({ MakeSerialFinish(), L"" });

    return steps;
}





