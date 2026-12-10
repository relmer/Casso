#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage
//
//  The CassoLink disk offered to ADTPro's client on the wizard's connection,
//  received by typing its file name, with the steps in ADTPro and a bar as
//  ADTPro receives it. The steps are the startup menu key, the Configure
//  settings for a serial cable or an Ethernet card, Receive, and writing the
//  disk. A hint below them is for a HOST TIMEOUT message. Next is
//  enabled once the whole disk is sent. Leaving the page withdraws the offer;
//  going on switches an Uthernet II to the connection CassoLink uses after
//  boot.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardAdtProPage : public LinkWizardPageBase
{
public:
    LinkWizardAdtProPage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnter     () override;
    bool  OnNext      () override;
    void  OnBack      () override;
    int   GetNextPage () const override;
    void  Poll        (int64_t nowMs) override;

    //  The file name typed in ADTPro's Receive.
    const std::wstring  & GetFileName () const { return m_fileName; }

    static constexpr const wchar_t *  kpszHeading         = L"Send the CassoLink disk with ADTPro";
    static constexpr const wchar_t *  kpszIntro           = L"Follow these steps on your Apple. The next page opens once ADTPro has the whole disk.";
    static constexpr const wchar_t *  kpszStep1           = L"1. Boot your ADTPro disk on your Apple.";
    static constexpr const wchar_t *  kpszStartup         = L"{}. At ADTPro's startup menu, press {}.";
    static constexpr const wchar_t *  kpszConfig          = L"{}. Choose Configure, set COMMS DEVICE to {} and BAUD RATE to {}, and press Return.";
    static constexpr const wchar_t *  kpszConfigEth       = L"{}. Choose Configure. Use the right arrow to set ETHERNET SLOT to {}. Press the down arrow until you get to the line after CONFIGURE DHCP, type {} for SERVER IP ADDR, press the down arrow, and press Return.";
    static constexpr const wchar_t *  kpszReceive         = L"{}. Choose Receive, type {}, and press Return.";
    static constexpr const wchar_t *  kpszWrite           = L"{}. Choose the drive with your blank disk, and press Return.";
    static constexpr const wchar_t *  kpszFile140         = L"CASSOLINK.DSK";
    static constexpr const wchar_t *  kpszFile800         = L"CASSOLINK.PO";
    static constexpr const wchar_t *  kpszIIcPort1        = L"SSC SLOT 1 (port 1, the printer port)";
    static constexpr const wchar_t *  kpszIIcPort2        = L"SSC SLOT 2 (port 2, the modem port)";
    static constexpr const wchar_t *  kpszIIgs            = L"IIGS MODEM (the modem port)";
    static constexpr const wchar_t *  kpszApple3          = L"/// SERIAL";
    static constexpr const wchar_t *  kpszSsc             = L"SSC SLOT {}";
    static constexpr const wchar_t *  kpszKeySerial       = L"S";
    static constexpr const wchar_t *  kpszKeyAudio        = L"A";
    static constexpr const wchar_t *  kpszKeyEthernet     = L"E";
    static constexpr const wchar_t *  kpszAddress         = L"your PC's address";
    static constexpr const wchar_t *  kpszTimeoutSerial   = L"If HOST TIMEOUT appears in ADTPro, check COMMS DEVICE on your Apple, then the COM port on your PC.";
    static constexpr const wchar_t *  kpszTimeoutEthernet = L"If HOST TIMEOUT appears in ADTPro, check SERVER IP ADDR on your Apple.";
    static constexpr const wchar_t *  kpszChoosePort      = L"Go back and choose the COM port your serial cable is plugged into. ADTPro can't be found with Any.";

    //  ADTPro's COMMS DEVICE choice for the checklist's serial port.
    static std::wstring  GetCommsDevice (const LinkWizardChecklist & checklist);

    //  The key pressed at ADTPro's startup menu, empty for no medium.
    static std::wstring  GetStartupKey (LinkWizardMedium medium);

    //  False on the Apple ///, which has no startup menu in ADTPro's client.
    static bool  HasStartupMenu (const LinkWizardChecklist & checklist);

    //  The Configure step for a serial cable or an Ethernet card, empty
    //  for the other connections. The first address is the PC's.
    static std::wstring  GetConfigText (const LinkWizardChecklist       & checklist,
                                        LinkWizardMedium                  medium,
                                        int                               step,
                                        DWORD                             baud,
                                        const std::vector<std::wstring> & addresses);

    //  The line under the steps for HOST TIMEOUT, empty for audio.
    static std::wstring  GetTimeoutHint (LinkWizardMedium medium);


private:
    void  Offer ();

    DxuiLabel     * m_startup  = nullptr;
    DxuiLabel     * m_config   = nullptr;
    DxuiLabel     * m_receive  = nullptr;
    DxuiLabel     * m_write    = nullptr;
    DxuiLabel     * m_timeout  = nullptr;
    DxuiButton    * m_tryAgain = nullptr;
    std::wstring    m_fileName;
    bool            m_isDone   = false;
};
