#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticReport.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveKind
//
//  The 3.5-inch kinds are listed with their computer and have no tests.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveKind : Byte
{
    DiskII,
    Apple525,
    BuiltIn525,
    Unidisk35,
    Apple35
};





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePositionKind
//
////////////////////////////////////////////////////////////////////////////////

enum class DrivePositionKind : Byte
{
    BuiltIn,
    External,
    Slot
};





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePosition
//
//  Where a drive is on a computer. slot and driveNumber are meaningful for a
//  Slot position only.
//
////////////////////////////////////////////////////////////////////////////////

struct DrivePosition
{
    DrivePositionKind  kind        = DrivePositionKind::Slot;
    Byte               slot        = 0;
    Byte               driveNumber = 0;
    DriveController    controller  = DriveController::DiskII;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Computer
//
//  lastConnection and lastSeen are ISO 8601 UTC timestamps, empty for a
//  computer that has not connected. isEmulated is set when the computer
//  connects: true for Casso's emulator, false for a real Apple. It has no
//  value for a computer that hasn't connected since it was added.
//
////////////////////////////////////////////////////////////////////////////////

struct Computer
{
    std::string          id;
    std::string          label;
    std::string          model;
    std::string          lastConnection;
    std::string          lastSeen;
    std::optional<bool>  isEmulated;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Drive
//
//  A drive is on a computer at a position, or not attached (computerId is
//  empty and position is not used). isDetected is set by a connection and is
//  not saved. isEmulated is the computer's, from when the drive was last on
//  one whose kind is known, so a drive on an emulator never moves to a real
//  Apple, or the reverse.
//
////////////////////////////////////////////////////////////////////////////////

struct Drive
{
    std::string          id;
    std::string          label;
    DriveKind            kind       = DriveKind::Apple525;
    bool                 isBuiltIn  = false;
    std::string          computerId;
    DrivePosition        position;
    bool                 isDetected = false;
    std::optional<bool>  isEmulated;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSide
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskSide : Byte
{
    A,
    B
};





////////////////////////////////////////////////////////////////////////////////
//
//  TestDisk
//
//  One side of a disk. id is 16 bytes as 32 hex digits, which format and
//  verify writes on that side. A disk that has two sides in the catalog has
//  an entry for each, with the label on that side, and otherSideId is the
//  other one's.
//
//  isByName is true for a disk the user picked by its label, whose ID isn't on
//  it yet. Formatting it as the same disk writes the ID. A disk that was
//  formatted with another ID before it was picked has that ID in writtenIds,
//  and a run with it is a run of this disk.
//
////////////////////////////////////////////////////////////////////////////////

struct TestDisk
{
    static constexpr size_t  kIdHexLength = 32;

    std::string  id;
    std::string  label;
    bool         isReference = false;
    DiskSide     side        = DiskSide::A;
    std::string  otherSideId;
    bool         isByName    = false;

    std::vector<std::string>  writtenIds;

    //  True for the one entry of a disk that is in a list of disks.
    bool  IsFirstSide () const { return side == DiskSide::A || otherSideId.empty(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticRunKind
//
//  Test is a run of one test, Suite the full suite, and Quick the quick suite,
//  which doesn't count toward verifying a drive.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiagnosticRunKind : Byte
{
    Test,
    Suite,
    Quick
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticRun
//
//  One saved run: a single test or the suite. reports has the results of each
//  test in it. diskId is empty when the disk has no ID and the user hasn't
//  picked one. isDiskPicked is true when the user picked the disk, and false
//  when its ID was read from it. imagePath is the last disk image that was saved
//  from the run's data, or empty.
//
////////////////////////////////////////////////////////////////////////////////

struct DiagnosticRun
{
    std::string                    id;
    DiagnosticRunKind              kind         = DiagnosticRunKind::Test;
    std::string                    timestamp;
    std::string                    computerId;
    std::string                    driveId;
    std::string                    diskId;
    DiagnosticStatus               status       = DiagnosticStatus::Running;
    std::vector<DiagnosticReport>  reports;
    bool                           isDiskPicked = false;
    std::string                    imagePath;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskOrder
//
//
//  The order of a list of disks: the one tested last first, or by label.
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskOrder : Byte
{
    LatestTest,
    Name
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticCatalogData
//
//  The contents of Catalog.json. nextId is the counter that makes computer,
//  drive, and run ids.
//
////////////////////////////////////////////////////////////////////////////////

struct DiagnosticCatalogData
{
    int                    nextId    = 1;
    std::vector<Computer>  computers;
    std::vector<Drive>     drives;
    std::vector<TestDisk>  disks;
    DiskOrder              diskOrder = DiskOrder::LatestTest;
};
