#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapChoices
//
//  How the Apple at the other end of a connection is started by Bootstrap
//  the Apple: the port it is connected through, a Super Serial Card's slot,
//  the //c serial port, and on //c port 1 the operating system booted. The
//  choices are saved for each connection, by its name.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkBootstrapChoices
{
    enum class Port
    {
        SuperSerialCard,
        AppleIIcSerial,
        Cassette,
        AppleIIgsModem,
    };

    enum class Os
    {
        None,
        Dos33,
        ProDos,
    };

    static constexpr int  kDefaultSlot    = 2;
    static constexpr int  kDefaultIIcPort = 2;
    static constexpr int  kMinSlot        = 1;
    static constexpr int  kMaxSlot        = 7;

    Port  port    = Port::SuperSerialCard;
    int   slot    = kDefaultSlot;
    int   iicPort = kDefaultIIcPort;
    Os    os      = Os::None;

    JsonValue    ToJson      () const;
    static bool  TryFromJson (const JsonValue & value, LinkBootstrapChoices & outChoices);

    bool  operator== (const LinkBootstrapChoices &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkBootstrapSteps
//
//  The steps Bootstrap the computer shows for a set of choices. Each step is a
//  sentence, and the command typed on the Apple, if any, which the dialog
//  draws in a monospace box.
//
////////////////////////////////////////////////////////////////////////////////

class LinkBootstrapSteps
{
public:
    struct Step
    {
        std::wstring  text;
        std::wstring  command;
    };

    //  What the steps for the cassette input depend on: whether the link
    //  itself is over the cassette ports, the monitor command that reads the
    //  audio, and how long the audio is.
    struct Cassette
    {
        bool          cassetteLink = false;
        std::wstring  readCommand;
        int           seconds      = 0;
    };

    static constexpr int    kSerialSeconds = 40;
    static constexpr DWORD  kModemBaud     = 9600;     // the typed loader's speed

    static constexpr const wchar_t *  kpszAtPrompt = L"At the computer's ] prompt, type this and press Return:";
    static constexpr const wchar_t *  kpszThenType = L"Then type this and press Return:";
    static constexpr const wchar_t *  kpszPowerOff = L"Turn the computer off, remove the disk (this is important!), then turn it back on and press Ctrl+Reset to get to the ] prompt.";
    static constexpr const wchar_t *  kpszCtrlA    = L"Press Ctrl+A, then type this and press Return:";
    static constexpr const wchar_t *  kpszDial     = L"Type this to dial your PC through the Wi-Fi modem, press Return, and wait for CONNECT:";
    static constexpr const wchar_t *  kpszDialCmd  = L"ATDT {}:{}";

    static std::vector<Step>  Build (const LinkBootstrapChoices & choices, const Cassette & cassette);

    //  The steps for a Wi-Fi modem at `baud`, which dial `address` and `port`;
    //  empty for any speed but kModemBaud.
    static std::vector<Step>  BuildForModem (const LinkBootstrapChoices & choices, DWORD baud, const std::wstring & address, uint16_t port);

    //  The POKE line for //c port 1, with a space before and after each colon.
    static std::wstring       BuildPort1Pokes (LinkBootstrapChoices::Os os);

private:
    static std::wstring       MakeSerialFinish ();
    static int                GetSerialSlot    (const LinkBootstrapChoices & choices);
};
