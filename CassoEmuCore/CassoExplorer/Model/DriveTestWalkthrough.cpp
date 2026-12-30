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
      L"When a disk doesn't read, is the problem the disk or the drive? Casso Drive Test helps you find out.\n\n"
      L"This tour uses an example computer with example results. Your computers and results come back when the tour ends." },

    { Area::Tree, Node::Drive, L"Computers, drives, and disks",
      L"Each computer that you connect is listed here with its drives, and each drive with its past results. The disks that you "
      L"test are listed below the computers." },

    { Area::Summary, Node::Drive, L"A drive's page",
      L"The boxes show the latest results for the drive. A green dot is good, yellow is a warning, and red is bad.\n\n"
      L"This drive is verified: it passed the full suite and the alignment test. When a disk fails in a verified drive, the disk "
      L"is the likely problem." },

    { Area::Tests, Node::Drive, L"Tests that erase the disk",
      L"Some tests write to the disk and erase it, so use a scratch disk for those. The others only read the disk. The buttons "
      L"are grouped so that you can tell them apart." },

    { Area::DriveTests, Node::Drive, L"Which test to run first",
      L"Start with the full suite. It checks everything about the drive and takes about 40 minutes.\n\n"
      L"After you clean the head or adjust the speed, the quick suite is enough." },

    { Area::RunGrid, Node::Run, L"While a test runs",
      L"The results appear as the test runs, such as this map of the disk's sectors. You can stop a test at any time.\n\n"
      L"A test that erases the disk checks it first, and asks before it erases a disk that has data on it." },

    { Area::DiskPicture, Node::Disk, L"Testing a disk",
      L"The read test checks a disk without changing it. Name the disk, and you can compare its results from different drives.\n\n"
      L"The two sides of a disk can have different names." },

    { Area::Tree, Node::Drive, L"Past results",
      L"Every result is saved. Right-click one to delete it, or to move it to another drive if it's under the wrong one.\n\n"
      L"Export report, at the top of the window, saves a drive's results as a file that you can send to someone." },

    { Area::HelpLink, Node::Run, L"How each test works",
      L"Choose How this test works on a test or a saved result to learn what the test checks and what to do if it fails.\n\n"
      L"To see this tour again, choose Tour at the top of the window." },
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
        case Node::Drive: id = DriveTestTreeModel::MakeDriveNodeId (DriveTestExample::kGoodDriveId);                                  break;
        case Node::Run:   id = DriveTestTreeModel::MakeRunNodeId   (DriveTestExample::kSlowDriveId, DriveTestExample::kReadWriteRunId); break;
        case Node::Disk:  id = DiskTreeNodes::MakeSideId           (DriveTestExample::kDiskId);                                       break;
    }

    return id;
}





