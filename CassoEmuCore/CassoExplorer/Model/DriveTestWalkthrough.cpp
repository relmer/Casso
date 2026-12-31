#include "Pch.h"

#include "CassoExplorer/Model/DriveTestWalkthrough.h"
#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveTestExample.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"





using Area = DriveTestTourArea;
using Node = DriveTestWalkthrough::Node;



static const DriveTestWalkthrough::Step  s_kSteps[] =
{
    { Area::None, Node::Drive, L"Casso Drive Test",
      L"When a disk can't be read, is the problem the disk or the drive? Run Casso Drive Test to find out.\n\n"
      L"This tour uses an example computer. Your computers and runs are hidden until the tour ends." },

    { Area::Tree, Node::Drive, L"Computers, drives, and disks",
      L"Computers you've connected are listed here. Under each computer are its drives, and under each drive are its past "
      L"runs.\n\n"
      L"External drives that aren't attached to a computer are under Not attached. Disks you've tested are under Disks." },

    { Area::DriveTable, Node::Computer, L"Changing a computer's drives",
      L"When you attach a different external drive, choose the computer, then choose that drive in the Drives list, or New "
      L"drive if it isn't listed. The drive that was there moves to Not attached, and its runs stay with it.\n\n"
      L"You can also drag a drive to a computer or to Not attached, or right-click it and choose Move to." },

    { Area::Summary, Node::Drive, L"A drive's page",
      L"Each box is one test's latest result. Green is good, yellow is a warning, red is bad, and gray is not tested. Choose a "
      L"box to see that test's past runs.\n\n"
      L"A drive is verified after it passes the full suite, and either the alignment test or a cross-check. When a disk can't be "
      L"read in a verified drive, the disk is probably the problem." },

    { Area::Tests, Node::Drive, L"Destructive tests",
      L"A destructive test erases the disk in the drive, so use a scratch disk. You're asked before a disk that has data on it "
      L"is erased." },

    { Area::DriveTests, Node::Drive, L"Which test to run first",
      L"Start with the full suite and a scratch disk. It tests the speed, the stepper, and reading and writing, and takes about "
      L"30 minutes. At the end, insert a commercial disk for the alignment test, which verifies the drive.\n\n"
      L"After you clean the head or adjust the speed, the quick suite rechecks the drive in about 5 minutes." },

    { Area::RunGrid, Node::Run, L"While a test runs",
      L"The map fills in as each sector is tested. You can stop the test at any time." },

    { Area::DiskPicture, Node::Disk, L"Testing a disk",
      L"The read test checks every sector without changing the disk, and lists the files on bad sectors. Give the disk a name "
      L"to compare its runs in different drives. Each side can have a different name." },

    { Area::Tree, Node::Run, L"Past runs",
      L"Every run is saved. Right-click a run to delete it or move it to another drive.\n\n"
      L"Export report saves a drive's results as an HTML file to share." },

    { Area::HelpLink, Node::Run, L"How each test works",
      L"Every test and saved run has a How this test works link. It opens the help for that test: what it checks, and what to do "
      L"if it fails.\n\n"
      L"To take this tour again, choose Tour at the top of the window." },
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalkthrough::GetSteps
//
////////////////////////////////////////////////////////////////////////////////

std::span<const DriveTestWalkthrough::Step> DriveTestWalkthrough::GetSteps()
{
    return s_kSteps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalkthrough::BuildSteps
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiWalkthroughStep> DriveTestWalkthrough::BuildSteps()
{
    std::vector<DxuiWalkthroughStep>  steps;



    for (const Step & step : s_kSteps)
    {
        steps.push_back ({ (step.area == Area::None) ? DxuiWalkthroughStep::kNoArea : (int) step.area, step.title, step.body });
    }

    return steps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalkthrough::GetNodeId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestWalkthrough::GetNodeId (Node node)
{
    std::wstring  id;



    switch (node)
    {
        case Node::Computer: id = DriveTestTreeModel::MakeComputerNodeId (DriveTestExample::kComputerId);                                break;
        case Node::Drive:    id = DriveTestTreeModel::MakeDriveNodeId    (DriveTestExample::kGoodDriveId);                               break;
        case Node::Run:      id = DriveTestTreeModel::MakeRunNodeId      (DriveTestExample::kSlowDriveId, DriveTestExample::kReadWriteRunId); break;
        case Node::Disk:     id = DiskTreeNodes::MakeSideId              (DriveTestExample::kDiskId);                                    break;
    }

    return id;
}





