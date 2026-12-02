#include "Pch.h"

#include "CassoExplorer/Model/LinkDiskChoices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::Build
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkDiskChoices::Choice> LinkDiskChoices::Build (LinkTransport transport, Target target)
{
    std::vector<Choice>  choices (3);
    Choice             & appleII = choices[0];
    Choice             & prodos  = choices[1];
    Choice             & apple3  = choices[2];
    bool                 block   = target == Target::BlockDrive;



    appleII.kind        = Kind::AppleIIBoot;
    appleII.label       = L"Boot disk for an Apple II";
    appleII.description = L"Starts CassoLink when the Apple boots it, with nothing to type.";

    prodos.kind         = Kind::ProDosVirtualDrives;
    prodos.label        = L"ProDOS disk with virtual drives";
    prodos.description  = L"A copy of your ProDOS disk with a CassoLink driver added. Once it boots, ProDOS has extra drives, "
                          L"each a disk image on this PC that the Apple reads and writes over the connection.";

    apple3.kind         = Kind::Apple3Boot;
    apple3.label        = L"Boot disk for an Apple ///";
    apple3.description  = L"A copy of your SOS disk that starts CassoLink when an Apple /// boots it.";

    if (transport == LinkTransport::Cassette)
    {
        appleII.enabled = false;
        appleII.reason  = L"A cassette connection is started with Bootstrap the Apple.";
    }
    else if (block)
    {
        appleII.enabled = false;
        appleII.reason  = L"This disk is made for a 5.25\" drive.";
    }

    if (!HasVirtualDrives (transport))
    {
        prodos.enabled = false;
        prodos.reason  = L"Virtual drives work over a serial cable, a Wi-Fi modem, an Uthernet II, or Casso's emulated serial port.";
    }
    else if (block)
    {
        prodos.enabled = false;
        prodos.reason  = L"This disk is made for a 5.25\" drive.";
    }

    if (!CanMakeSosDisk (transport))
    {
        apple3.enabled = false;
        apple3.reason  = L"An Apple /// connects through its serial port: a serial cable or a Wi-Fi modem.";
    }
    else if (block)
    {
        apple3.enabled = false;
        apple3.reason  = L"This disk is made for a 5.25\" drive.";
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::FindFirstEnabled
//
////////////////////////////////////////////////////////////////////////////////

int LinkDiskChoices::FindFirstEnabled (const std::vector<Choice> & choices)
{
    auto  found = std::find_if (choices.begin(), choices.end(), [] (const Choice & choice) { return choice.enabled; });



    return (found == choices.end()) ? -1 : (int) (found - choices.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::NeedsUsersDisk
//
////////////////////////////////////////////////////////////////////////////////

bool LinkDiskChoices::NeedsUsersDisk (Kind kind)
{
    return kind == Kind::ProDosVirtualDrives || kind == Kind::Apple3Boot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::HasVirtualDrives
//
////////////////////////////////////////////////////////////////////////////////

bool LinkDiskChoices::HasVirtualDrives (LinkTransport transport)
{
    return transport == LinkTransport::Serial || transport == LinkTransport::Tcp || transport == LinkTransport::Emulated
        || transport == LinkTransport::WifiModem || transport == LinkTransport::Uthernet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::CanMakeSosDisk
//
////////////////////////////////////////////////////////////////////////////////

bool LinkDiskChoices::CanMakeSosDisk (LinkTransport transport)
{
    return transport == LinkTransport::Serial || transport == LinkTransport::WifiModem;
}
