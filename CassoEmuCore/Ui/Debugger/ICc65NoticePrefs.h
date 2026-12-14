#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  ICc65NoticePrefs
//
//  The user preferences behind the cc65 notice infobar: the full paths of the
//  debug files whose infobar was shown, and whether "Don't show again" turned
//  the infobar off for every file.
//
////////////////////////////////////////////////////////////////////////////////

class ICc65NoticePrefs
{
public:
    virtual ~ICc65NoticePrefs() = default;

    virtual bool  IsCc65NoticeHidden         () = 0;
    virtual void  SetCc65NoticeHidden        (bool isHidden) = 0;
    virtual bool  HasCc65NoticeBeenShown     (const std::string & fullPath) = 0;
    virtual void  AddCc65NoticeShownPath     (const std::string & fullPath) = 0;
    virtual void  ClearCc65NoticeShownPaths  () = 0;
};
