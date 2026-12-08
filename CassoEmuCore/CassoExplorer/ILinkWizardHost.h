#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkDiskChoices.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoLink/Audio/WasapiCassetteAudio.h"
#include "CassoLink/CassoLinkSettings.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ILinkWizardHost
//
//  The CassoLink wizard's calls into CassoLink, and its only ones: the
//  wizard's connection, the bootstrap, the disk offered to ADTPro, the
//  CassoLink disk written to a drive or saved as an image, the link's state,
//  the PC's ports and sound devices, the saved connection, the tour, and the
//  help. Tests implement it with a fake.
//
////////////////////////////////////////////////////////////////////////////////

class ILinkWizardHost
{
public:
    using BootstrapDone = std::function<void (const std::wstring & error)>;

    virtual ~ILinkWizardHost() = default;

    //  The connection the wizard uses before Finish, not saved; null
    //  removes it and stops it.
    virtual void  SetWizardLink (const CassoLinkSettings * settings) = 0;

    //  The loader typed or played into the Apple for the choices. done runs
    //  with empty text once the program runs, or with the reason it didn't.
    virtual HRESULT  StartBootstrap (const std::string & link, const LinkBootstrapChoices & choices, BootstrapDone done) = 0;

    //  A disk image offered to ADTPro's client on the connection, from memory.
    virtual HRESULT            OfferDisk        (const std::string & link, const std::string & fileName, std::vector<Byte> bytes) = 0;
    virtual void               WithdrawDisk     (const std::string & link)                                                       = 0;
    virtual LinkOfferProgress  GetOfferProgress (const std::string & link) const                                                 = 0;

    //  The CassoLink disk written to one of the Apple's drives, with no
    //  dialogs, job window, or message box. onNoDisk runs when the drive has
    //  no disk.
    virtual void  StartDiskWrite (const std::string & link, int drive, LinkDiskChoices::Kind kind, const std::wstring & usersDisk, std::function<void()> onNoDisk) = 0;

    //  The write running, or its result once it ends, until the next write
    //  starts or the wizard's connection is cleared.
    virtual LinkWriteProgress  GetDiskWriteProgress (const std::string & link) const = 0;

    //  The Apple's drives on the connection, once read.
    virtual std::vector<LinkTreeEntry::Drive>  GetDrives (const std::string & link) const = 0;

    //  The CassoLink disk saved as an image file; returns the error's text,
    //  empty on success. sosDiskPath is the user's SOS disk for an Apple ///
    //  disk, and the user's ProDOS disk for a virtual drives disk.
    virtual std::wstring  SaveImage (const std::wstring & path, LinkDiskChoices::Size size, LinkDiskChoices::Kind kind, const CassoLinkSettings & settings,
                                     const std::wstring & sosDiskPath) = 0;

    //  Whether the Apple replies on the connection.
    virtual bool  IsConnectionReplying (const std::string & link) const = 0;

    //  The PC's COM ports, and its sound outputs or inputs.
    virtual HRESULT  ListComPorts     (std::vector<std::wstring> & outPorts)                      = 0;
    virtual HRESULT  ListAudioDevices (bool inputs, std::vector<AudioDeviceChoice> & outDevices) = 0;

    //  The saved connection with the settings' name, saved first when there
    //  is none; returns its name.
    virtual std::string  FindOrAddConnection (const CassoLinkSettings & settings) = 0;

    //  The CassoLink walkthrough.
    virtual void  StartTour() = 0;

    //  The CassoLink help page.
    virtual void  ShowHelp() = 0;
};
