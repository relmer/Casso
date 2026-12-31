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
    appleII.description = L"A bootable CassoLink disk, no manual bootstrapping required.";

    prodos.kind         = Kind::ProDosVirtualDrives;
    prodos.label        = L"ProDOS disk with virtual drives";
    prodos.description  = L"A bootable ProDOS disk with a CassoLink virtual disk driver added. Transparently access disk images "
                          L"on your PC using their volume names or slot 7 drive 1/2 over a CassoLink connection.";

    apple3.kind         = Kind::Apple3Boot;
    apple3.label        = L"Boot disk for an Apple ///";
    apple3.description  = L"For the connoisseur of rare, vintage hardware: an SOS boot disk for CassoLink.";

    if (transport == LinkTransport::Cassette)
    {
        appleII.enabled = false;
        appleII.reason  = L"A cassette connection is started with Bootstrap the computer.";
    }

    if (!HasVirtualDrives (transport))
    {
        prodos.enabled = false;
        prodos.reason  = L"Virtual drives work over a serial cable, a Wi-Fi modem, an Uthernet II, or Casso's emulated serial port.";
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





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::CanBeSize
//
////////////////////////////////////////////////////////////////////////////////

bool LinkDiskChoices::CanBeSize (Kind kind, Size size)
{
    return size == Size::Disk525 || kind != Kind::Apple3Boot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::GetBlocks
//
////////////////////////////////////////////////////////////////////////////////

size_t LinkDiskChoices::GetBlocks (Size size)
{
    return (size == Size::Disk35) ? 1600 : 280;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::GetFilterLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * LinkDiskChoices::GetFilterLabel (Size size)
{
    return (size == Size::Disk35) ? L"800K disk images (*.po, *.2mg, *.hdv, *.dc42)"
                                  : L"140K disk images (*.dsk, *.do, *.po, *.woz, *.nib, *.nb2, *.app, *.2mg)";
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::GetFilterPattern
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * LinkDiskChoices::GetFilterPattern (Size size)
{
    return (size == Size::Disk35) ? L"*.po;*.2mg;*.hdv;*.dc42"
                                  : L"*.dsk;*.do;*.po;*.woz;*.nib;*.nb2;*.app;*.2mg";
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkDiskChoices::IsSizeExtension
//
////////////////////////////////////////////////////////////////////////////////

bool LinkDiskChoices::IsSizeExtension (Size size, const std::wstring & path)
{
    std::wstring  extension = std::filesystem::path (path).extension().wstring();
    std::wstring  pattern   = GetFilterPattern (size);
    size_t        start     = 0;



    while (!extension.empty() && start < pattern.size())
    {
        size_t  end = pattern.find (L';', start);

        end = (end == std::wstring::npos) ? pattern.size() : end;

        //  Each pattern is "*" and the extension.
        if (_wcsicmp (pattern.substr (start + 1, end - start - 1).c_str(), extension.c_str()) == 0)
        {
            return true;
        }

        start = end + 1;
    }

    return false;
}
