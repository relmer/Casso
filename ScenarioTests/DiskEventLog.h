#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/IDisk2EventSink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskEventLog
//
//  The head's steps and the sectors read, each with the time in cycles.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskEventLog : IDisk2EventSink
{
    void OnMotorCommandOn()  override {}
    void OnMotorEngaged()    override { Add ("motor on"); }
    void OnMotorCommandOff() override {}
    void OnMotorDisengaged() override { Add ("motor off"); }

    void OnHeadStep      (int, int newQt)                override { position = newQt; highest = std::max (highest, newQt); Add (std::format ("step {}", newQt / 4.0)); }
    void OnHeadBump      (int atQt)                      override { position = atQt;  Add (std::format ("bump {}", atQt / 4.0)); }
    void OnAddressMark   (int track, int sector, int)    override { lastMark = cycles; Add (std::format ("addr {} t{} s{}", position / 4.0, track, sector)); }
    void OnDataMarkRead  (int track, int sector, int, std::span<const Byte>) override { lastMark = cycles; reads++; Add (std::format ("data {} t{} s{}", position / 4.0, track, sector)); }
    void OnDataMarkWrite (int track, int sector, int, std::span<const Byte>) override { Add (std::format ("WRITE {} t{} s{}", position / 4.0, track, sector)); }

    void OnDriveSelect  (int drive) override { Add (std::format ("drive {}", drive + 1)); }
    void OnDiskInserted (int) override {}
    void OnDiskEjected  (int) override {}

    void Add (const std::string & text) { lines += std::format ("{:>12} {}\n", cycles, text); }

    uint64_t     cycles   = 0;
    int          position = 0;
    std::string  lines;
    int          highest  = 0;      // quarter tracks
    uint64_t     lastMark = 0;      // the cycles at the last sector read
    int          reads    = 0;      // data fields
};
