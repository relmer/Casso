#pragma once

#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "DriveRunFixtures.h"
#include "CassoExplorer/Model/DriveRunRecorder.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPagesFixture
//
//  The data the drive test window's pages work from, in memory: a store on the
//  in-memory file system with one computer that is connected, the drives at
//  its detected positions, and the services a page is given. Runs are saved
//  from the run fixtures.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveTestPagesFixture
{
    using End = DriveRunFixtures::End;

    static constexpr const wchar_t *  kRoot = L"C:/Profile";
    static constexpr const char *     kNow  = "2026-12-12T10:00:00Z";
    static constexpr const char *     kLink = "Home";

    InMemoryFileSystem         fs;
    DiagnosticStore            store;
    DriveTestConnections       connections;
    DriveRunRecorder           recorder;
    DriveRunsByDrive           runs;
    DriveTestServices          services;
    std::string                computerId;
    std::string                driveId;
    std::vector<std::wstring>  changes;


    explicit DriveTestPagesFixture (const char * model = "Apple //e") : store (fs, kRoot), connections (store), recorder (store, connections)
    {
        DriveTestLinkInfo  info;
        bool               isChanged = false;



        info.link      = kLink;
        info.model     = model;
        info.isReady   = true;
        info.positions = DriveTestConnections::GetDetectedPositions (info.model, DriveController::DiskII, DriveRunFixtures::kBothDrives);

        connections.Sync ({ info }, kNow, isChanged);

        computerId = store.GetCatalog().computers[0].id;

        services.store       = &store;
        services.connections = &connections;
        services.getRuns     = [this]() -> const DriveRunsByDrive & { return runs; };
        services.getNow      = []() { return std::string (kNow); };
        services.getRunState = [] (const std::string &) { return DriveRunState::Idle; };
        services.onChanged   = [this] (const std::wstring & nodeId) { changes.push_back (nodeId); };
    }


    //  Saves a run of the kind and end, and returns its id.
    std::string  Save (DriveTestKind kind, End end)
    {
        DriveTestPageModel  model = (kind == DriveTestKind::Speed)   ? DriveRunFixtures::MakeSpeed (end)   :
                                    (kind == DriveTestKind::Verify)  ? DriveRunFixtures::MakeVerify (end)  :
                                    (kind == DriveTestKind::Stepper) ? DriveRunFixtures::MakeStepper (end) :
                                    (kind == DriveTestKind::Alignment) ? DriveRunFixtures::MakeAlignment (end) : DriveRunFixtures::MakeCapture (end);
        std::vector<DiagnosticRun>  saved;
        size_t                      unreadable = 0;



        recorder.Record (kLink, kind, model, kNow, driveId);
        store.ListRuns (driveId, saved, unreadable);

        runs[driveId] = saved;

        return saved.back().id;
    }


    //  The connection ends: the computer is not connected and its drives are
    //  not detected.
    void  Disconnect()
    {
        bool  isChanged = false;



        connections.Sync ({}, kNow, isChanged);
    }


    //  The id of the drive at the position, or empty.
    std::string  FindDriveAt (DrivePositionKind kind, Byte driveNumber) const
    {
        std::string  id;



        for (const Drive & drive : store.GetCatalog().drives)
        {
            bool  isIt = drive.computerId == computerId && drive.position.kind == kind && (kind != DrivePositionKind::Slot || drive.position.driveNumber == driveNumber);



            id = isIt ? drive.id : id;
        }

        return id;
    }
};
