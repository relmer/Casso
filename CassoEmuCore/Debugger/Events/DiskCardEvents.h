#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/Disk2Event.h"
#include "Machines/Apple2/Common/IDisk2EventSink.h"

class Disk2Controller;
class MachineEventFeed;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCardEvents
//
//  One Disk II card's events for the machine's feed. An event's slot is the
//  card's, and its drive is the card's active drive, read at construction and
//  followed by drive selects after it.
//
////////////////////////////////////////////////////////////////////////////////

class DiskCardEvents : public IDisk2EventSink
{
public:
    DiskCardEvents (MachineEventFeed & feed, Disk2Controller & controller);

    // IDisk2EventSink
    void  OnMotorCommandOn       () override;
    void  OnMotorEngaged         () override;
    void  OnMotorCommandOff      () override;
    void  OnMotorDisengaged      () override;
    void  OnHeadStep             (int prevQt, int newQt) override;
    void  OnHeadBump             (int atQt) override;
    void  OnAddressMark          (int track, int sector, int volume) override;
    void  OnDataMarkRead         (int track, int sector, int volume, std::span<const Byte> bytes) override;
    void  OnDataMarkWrite        (int track, int sector, int volume, std::span<const Byte> bytes) override;
    void  OnReadStall            (int quarterTrack) override;
    void  OnAddressChecksumError (int track, int sector, int volume) override;
    void  OnDataChecksumError    (int track, int sector, int volume, std::span<const Byte> bytes) override;
    void  OnDataFieldCutOff      (int track, int sector, int volume) override;
    void  OnDataWithoutAddress   (std::span<const Byte> bytes) override;
    void  OnWriteProtected       () override;
    void  OnDriveSelect          (int drive) override;

    //  The disk log's rows for these are from the input journal, which has the
    //  image's path.
    void  OnDiskInserted         (int drive) override { (void) drive; }
    void  OnDiskEjected          (int drive) override { (void) drive; }

private:
    void  Emit (Disk2EventType type, int drive, const Disk2Event::Payload & payload, std::span<const Byte> bytes = {});

    MachineEventFeed  & m_feed;
    Disk2Controller   & m_controller;
    int                 m_drive = 0;
};
