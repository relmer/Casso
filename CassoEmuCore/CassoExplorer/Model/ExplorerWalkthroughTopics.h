#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerTopic / ExplorerArea
//
//  Casso Explorer's walkthrough topics, and the parts of the window a step
//  can outline. None is a step about a feature, with the whole window
//  dimmed.
//
////////////////////////////////////////////////////////////////////////////////

enum class ExplorerTopic
{
    General,
    DiskImage,
    Preview,
    Search,
    CassoLink,
    FullSend,
    StorageCards,
    DriveTest,
    Count,
};


enum class ExplorerArea
{
    Tabs,
    AddressBar,
    Search,
    CassoNode,
    CassoLinkNode,
    DriveTestNode,
    LinkDrives,
    NavigationPane,
    PreviewPane,
    PreviewFile,
    StatusBar,
    FolderMenu,
    DiskMenu,
    InspectorPreview,
    None,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughTopics
//
//  Each topic's key in the prefs, its Help > Walkthroughs label and its
//  steps.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerWalkthroughTopics
{
public:
    struct Step
    {
        ExplorerArea  area  = ExplorerArea::None;
        LPCWSTR       title = L"";
        LPCWSTR       body  = L"";
    };

    struct Topic
    {
        ExplorerTopic          id        = ExplorerTopic::General;
        const char           * key       = "";
        LPCWSTR                menuLabel = L"";
        std::span<const Step>  steps;
    };

    static std::span<const Topic>            GetTopics  ();
    static const Topic                     & GetTopic   (ExplorerTopic id);
    static std::vector<DxuiWalkthroughStep>  BuildSteps (ExplorerTopic id);
    static DxuiWalkthroughStep               BuildIntro ();
};
