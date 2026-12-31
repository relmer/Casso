#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"

struct LinkOfferProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage
//
//  The CassoLink disk offered to ADTPro's client on the wizard's connection,
//  received by typing its file name, with the steps in ADTPro and a bar as
//  ADTPro receives it. Each key or entry the user makes in ADTPro is a step:
//  the startup menu key, Configure's settings for a serial cable or an
//  Ethernet card, Receive, the file name, and the drive to write. A hint
//  below them is for a HOST TIMEOUT message, and a line under it reports
//  what has arrived from the Apple since the offer. Next is enabled once the
//  whole disk is sent. Leaving the page withdraws the offer; going on
//  switches an Uthernet II to the connection CassoLink uses after boot.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardAdtProPage : public LinkWizardPageBase
{
public:
    LinkWizardAdtProPage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnterPage () override;
    bool  OnNext      () override;
    void  OnBack      () override;
    int   GetNextPage () const override;
    void  Poll        (int64_t nowMs) override;

    //  The file name typed in ADTPro's Receive.
    const std::wstring  & GetFileName () const { return m_fileName; }

    //  The visible steps, and the line about what has arrived from the
    //  Apple, empty when it is hidden.
    std::vector<std::wstring>  GetStepText     () const;
    std::wstring               GetObservedText () const;
    std::wstring               GetDsrHintText  () const;

    static constexpr size_t  kMaxSteps = 10;

    static constexpr const wchar_t *  kpszHeading         = L"Send the CassoLink disk with ADTPro";
    static constexpr const wchar_t *  kpszIntro           = L"Follow these steps on the computer. The next page opens once ADTPro has the whole disk.";
    static constexpr const wchar_t *  kpszBoot            = L"{}. Boot your ADTPro disk on the computer.";
    static constexpr const wchar_t *  kpszStartup         = L"{}. At ADTPro's startup menu, press {}.";
    static constexpr const wchar_t *  kpszConfigure       = L"{}. Press G to choose Configure.";
    static constexpr const wchar_t *  kpszCommsDevice     = L"{}. Use the arrow keys to set COMMS DEVICE to {}.";
    static constexpr const wchar_t *  kpszBaudRate        = L"{}. Set BAUD RATE to {}.";
    static constexpr const wchar_t *  kpszEthernetSlot    = L"{}. Use the right arrow to set ETHERNET SLOT to {}.";
    static constexpr const wchar_t *  kpszServerAddress   = L"{}. Press the down arrow until you get to the line after CONFIGURE DHCP, and type {} for SERVER IP ADDR.";
    static constexpr const wchar_t *  kpszDownArrow       = L"{}. Press the down arrow.";
    static constexpr const wchar_t *  kpszBackToMenu      = L"{}. Press Return to go back to ADTPro's menu.";
    static constexpr const wchar_t *  kpszReceive         = L"{}. Press R to choose Receive.";
    static constexpr const wchar_t *  kpszFileName        = L"{}. Type {}, and press Return.";
    static constexpr const wchar_t *  kpszWrite           = L"{}. ADTPro lists your drives. Select the drive with your blank disk, and press Return.";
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
    static constexpr const wchar_t *  kpszTimeoutSerial   = L"If HOST TIMEOUT appears in ADTPro, check COMMS DEVICE on the computer, then the COM port on your PC.";
    static constexpr const wchar_t *  kpszTimeoutEthernet = L"If HOST TIMEOUT appears in ADTPro, check SERVER IP ADDR on the computer.";
    static constexpr const wchar_t *  kpszChoosePort      = L"Go back and choose the COM port your serial cable is plugged into. ADTPro can't be found with Any.";
    static constexpr const wchar_t *  kpszNothingYet      = L"Nothing has arrived from the computer yet.";
    static constexpr const wchar_t *  kpszNotAdtProSerial = L"Data is arriving from the computer, but it isn't ADTPro's. Check BAUD RATE in ADTPro.";
    static constexpr const wchar_t *  kpszNotAdtProAudio  = L"Data is arriving from the computer, but it isn't ADTPro's. Check the volume and the cable.";
    static constexpr const wchar_t *  kpszAsked           = L"ADTPro asked for {}.";
    static constexpr const wchar_t *  kpszDsrHint         = L"ADTPro sends only when the computer's DSR line reads ready. On an Apple //c, ADTPro supports the modem port. If nothing arrives, choose the one-time setup instead.";

    //  ADTPro's COMMS DEVICE choice for the checklist's serial port.
    static std::wstring  GetCommsDevice (const LinkWizardChecklist & checklist);

    //  The key pressed at ADTPro's startup menu, empty for no medium.
    static std::wstring  GetStartupKey (LinkWizardMedium medium);

    //  False on the Apple ///, which has no startup menu in ADTPro's client.
    static bool  HasStartupMenu (const LinkWizardChecklist & checklist);

    //  The numbered steps for the checklist and its medium. The first
    //  address is the PC's.
    static std::vector<std::wstring>  GetSteps (const LinkWizardChecklist       & checklist,
                                                LinkWizardMedium                  medium,
                                                DWORD                             baud,
                                                const std::vector<std::wstring> & addresses,
                                                const std::wstring              & fileName);

    //  The line under the steps for HOST TIMEOUT, empty for audio.
    static std::wstring  GetTimeoutHint (LinkWizardMedium medium);

    //  What has arrived from the Apple since the offer: the line's open
    //  failure, a request of ADTPro's, bytes that aren't ADTPro's, or
    //  nothing. Ethernet has no line for bytes that aren't ADTPro's.
    static std::wstring  DescribeObserved (LinkWizardMedium medium, const LinkOfferProgress & progress, const std::wstring & fileName);

    //  The DSR hint for a serial cable on an Apple //c while nothing has
    //  arrived; empty otherwise.
    static std::wstring  GetDsrHint (const LinkWizardChecklist & checklist, LinkWizardMedium medium, const LinkOfferProgress & progress);


private:
    void  Offer           ();
    void  ShowObserved    (const LinkOfferProgress & progress);

    static void  AddStep (std::vector<std::wstring> & ioSteps, const wchar_t * format, const std::wstring & value = std::wstring());

    std::vector<DxuiLabel *>   m_steps;
    DxuiLabel                * m_timeout   = nullptr;
    DxuiLabel                * m_observed  = nullptr;
    DxuiLabel                * m_dsrHint   = nullptr;
    DxuiButton               * m_tryAgain  = nullptr;
    std::wstring               m_fileName;
    LinkWizardMedium           m_medium    = LinkWizardMedium::None;
    bool                       m_isDone    = false;
};
