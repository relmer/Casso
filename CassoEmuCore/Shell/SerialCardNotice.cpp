#include "Pch.h"

#include "Shell/SerialCardNotice.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MakeForMachine
//
//  Firmware problems come first: without firmware, PR#n and IN#n jump into an
//  empty socket. A file that is present but did not load (unreadable, or the
//  wrong size) reads as invalid. An attachment problem is reported only when
//  the firmware is in order, since the infobar has room for one report. With
//  several cards, the first one in slot order that has a problem is reported.
//
////////////////////////////////////////////////////////////////////////////////

SerialCardNotice SerialCardNotice::MakeForMachine (
    const MachineConfig           & config,
    const vector<SerialCardState> & cards)
{
    SerialCardNotice  notice;



    for (const SlotConfig & slot : config.slots)
    {
        SerialCardState  state;

        if (notice.kind != SerialCardNoticeKind::None || !slot.enabled || slot.device != kpszSuperSerialCardDevice)
        {
            continue;
        }

        state.slot = slot.slot;

        for (const SerialCardState & card : cards)
        {
            state = (card.slot == slot.slot) ? card : state;
        }

        notice = MakeForCard (slot, state);
    }

    return notice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeForCard
//
//  One card's problem, or nothing.
//
////////////////////////////////////////////////////////////////////////////////

SerialCardNotice SerialCardNotice::MakeForCard (const SlotConfig & card, const SerialCardState & state)
{
    SerialCardNotice  notice;
    wstring           path   = TextEncoding::NarrowToWide (card.firmwarePath);



    if (card.firmwareStatus == SlotFirmwareStatus::Missing)
    {
        notice.kind    = SerialCardNoticeKind::FirmwareMissing;
        notice.text    = format (L"The Super Serial Card in slot {} has no firmware. Casso looked for {}.",
                                 card.slot, path);
        notice.actions = { kpszDownload, kpszDismiss };
    }
    else if (card.firmwareStatus != SlotFirmwareStatus::None && !state.hasFirmware)
    {
        notice.kind    = SerialCardNoticeKind::FirmwareInvalid;
        notice.text    = format (L"The Super Serial Card firmware at {} is not Apple's 2 KB ROM, so the card in "
                                 L"slot {} is running without firmware.",
                                 path, card.slot);
        notice.actions = { kpszDownload, kpszDismiss };
    }
    else if (!state.attachmentProblem.empty())
    {
        notice.kind    = SerialCardNoticeKind::AttachmentProblem;
        notice.text    = TextEncoding::NarrowToWide (state.attachmentProblem);
        notice.actions = { kpszDismiss };
    }

    return notice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeDownloading
//
////////////////////////////////////////////////////////////////////////////////

SerialCardNotice SerialCardNotice::MakeDownloading()
{
    SerialCardNotice  notice;



    notice.kind    = SerialCardNoticeKind::Downloading;
    notice.text    = L"Downloading the Super Serial Card firmware.";
    notice.actions = { kpszDismiss };

    return notice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeInstalled
//
//  The firmware is read when the machine is built, so it takes effect after a
//  restart, which rebuilds the machine.
//
////////////////////////////////////////////////////////////////////////////////

SerialCardNotice SerialCardNotice::MakeInstalled()
{
    SerialCardNotice  notice;



    notice.kind    = SerialCardNoticeKind::FirmwareInstalled;
    notice.text    = L"The Super Serial Card firmware is installed. Restart the machine to load it.";
    notice.actions = { kpszRestart, kpszDismiss };

    return notice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeDownloadFailed
//
////////////////////////////////////////////////////////////////////////////////

SerialCardNotice SerialCardNotice::MakeDownloadFailed (const string & error)
{
    SerialCardNotice  notice;



    notice.kind    = SerialCardNoticeKind::DownloadFailed;
    notice.text    = L"The Super Serial Card firmware could not be downloaded. " + TextEncoding::NarrowToWide (error);
    notice.actions = { kpszRetry, kpszDismiss };

    return notice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeForLinks
//
//  The infobar has room for one report, so the newest is shown; another
//  appears again when it is posted anew.
//
////////////////////////////////////////////////////////////////////////////////

SerialCardNotice SerialCardNotice::MakeForLinks (const vector<SerialLinkReports::Report> & reports)
{
    SerialCardNotice  notice;



    if (!reports.empty())
    {
        notice.kind    = SerialCardNoticeKind::LinkProblem;
        notice.text    = TextEncoding::NarrowToWide (reports.back().portTitle + ": " + reports.back().text);
        notice.actions = { kpszDismiss };
    }

    return notice;
}