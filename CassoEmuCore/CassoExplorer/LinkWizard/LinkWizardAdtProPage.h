#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardAdtProPage
//
//  The CassoLink disk offered to ADTPro's client on the wizard's connection,
//  received by typing its file name, with the steps in ADTPro and a bar as
//  ADTPro receives it. Next is enabled once the whole disk is sent. Leaving
//  the page withdraws the offer; going on switches an Uthernet II to the
//  connection CassoLink uses after boot.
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

    static constexpr const wchar_t *  kpszHeading  = L"Send the CassoLink disk with ADTPro";
    static constexpr const wchar_t *  kpszIntro    = L"Follow these steps on your Apple. The next page opens once ADTPro has the whole disk.";
    static constexpr const wchar_t *  kpszStep1    = L"1. Boot your ADTPro disk on your Apple.";
    static constexpr const wchar_t *  kpszConfig   = L"{}. Choose Configure, and set COMMS DEVICE to {} and BAUD RATE to {}.";
    static constexpr const wchar_t *  kpszReceive  = L"{}. Choose Receive, type {}, and press Return.";
    static constexpr const wchar_t *  kpszWrite    = L"{}. Write it to a blank disk.";
    static constexpr const wchar_t *  kpszFile140  = L"CASSOLINK.DSK";
    static constexpr const wchar_t *  kpszFile800  = L"CASSOLINK.PO";
    static constexpr const wchar_t *  kpszIIcPort1 = L"SSC SLOT 1 (port 1, the printer port)";
    static constexpr const wchar_t *  kpszIIcPort2 = L"SSC SLOT 2 (port 2, the modem port)";
    static constexpr const wchar_t *  kpszIIgs     = L"IIGS MODEM";
    static constexpr const wchar_t *  kpszSsc      = L"SSC SLOT {}";

    //  ADTPro's COMMS DEVICE choice for the checklist's serial port.
    static std::wstring  GetCommsDevice (const LinkWizardChecklist & checklist);


private:
    void  Offer ();

    DxuiLabel     * m_config   = nullptr;
    DxuiLabel     * m_receive  = nullptr;
    DxuiLabel     * m_write    = nullptr;
    DxuiButton    * m_tryAgain = nullptr;
    std::wstring    m_fileName;
    bool            m_isDone   = false;
};
