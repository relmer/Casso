#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTourArea
//
//  The part of the drive test window that a step of the tour is about. None is
//  the whole window.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveTestTourArea
{
    Tree,
    DriveTable,
    Summary,
    Tests,
    DriveTests,
    RunGrid,
    DiskPicture,
    HelpLink,
    None
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalkthrough
//
//  The steps of the drive test window's tour, and the tree node that is selected
//  for each one, which is in DriveTestExample.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestWalkthrough
{
public:
    enum class Node { Computer, Drive, Run, Disk };

    struct Step
    {
        DriveTestTourArea   area  = DriveTestTourArea::None;
        Node                node  = Node::Drive;
        const wchar_t     * title = L"";
        const wchar_t     * body  = L"";
    };

    static std::span<const Step>             GetSteps   ();
    static std::vector<DxuiWalkthroughStep>  BuildSteps ();
    static std::wstring                      GetNodeId  (Node node);
};





