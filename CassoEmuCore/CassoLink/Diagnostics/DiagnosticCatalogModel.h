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
//  computer that has not connected.
//
////////////////////////////////////////////////////////////////////////////////

struct Computer
{
    std::string  id;
    std::string  label;
    std::string  model;
    std::string  lastConnection;
    std::string  lastSeen;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Drive
//
//  A drive is on a computer at a position, or not attached (computerId is
//  empty and position is not used). isDetected is set by a connection and is
//  not saved.
//
////////////////////////////////////////////////////////////////////////////////

struct Drive
{
    std::string    id;
    std::string    label;
    DriveKind      kind       = DriveKind::Apple525;
    bool           isBuiltIn  = false;
    std::string    computerId;
    DrivePosition  position;
    bool           isDetected = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TestDisk
//
//  id is the disk's 16 bytes as 32 hex digits.
//
////////////////////////////////////////////////////////////////////////////////

struct TestDisk
{
    static constexpr size_t  kIdHexLength = 32;

    std::string  id;
    std::string  label;
    bool         isReference = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticRunKind
//
////////////////////////////////////////////////////////////////////////////////

enum class DiagnosticRunKind : Byte
{
    Test,
    Suite
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticRun
//
//  One saved run: a single test or the suite. reports has the results of each
//  test in it. diskId is empty when the disk has no ID.
//
////////////////////////////////////////////////////////////////////////////////

struct DiagnosticRun
{
    std::string                   id;
    DiagnosticRunKind             kind       = DiagnosticRunKind::Test;
    std::string                   timestamp;
    std::string                   computerId;
    std::string                   driveId;
    std::string                   diskId;
    DiagnosticStatus              status     = DiagnosticStatus::Running;
    std::vector<DiagnosticReport> reports;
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
    int                   nextId = 1;
    std::vector<Computer> computers;
    std::vector<Drive>    drives;
    std::vector<TestDisk> disks;
};
