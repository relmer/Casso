#pragma once

#include "Ui/Debugger/ICc65NoticePrefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MockCc65NoticePrefs
//
//  The cc65 notice's preferences in memory: the paths shown, how many times a
//  path was added, and whether the infobar was turned off.
//
////////////////////////////////////////////////////////////////////////////////

class MockCc65NoticePrefs : public ICc65NoticePrefs
{
public:
    bool                      isHidden = false;
    std::vector<std::string>  shownPaths;
    int                       addCount = 0;

    bool  IsCc65NoticeHidden  ()            override { return isHidden; }
    void  SetCc65NoticeHidden (bool hidden) override { isHidden = hidden; }

    bool  HasCc65NoticeBeenShown (const std::string & fullPath) override
    {
        return std::ranges::find (shownPaths, fullPath) != shownPaths.end();
    }

    void  AddCc65NoticeShownPath (const std::string & fullPath) override
    {
        shownPaths.push_back (fullPath);
        addCount++;
    }

    void  ClearCc65NoticeShownPaths() override { shownPaths.clear(); }
};
