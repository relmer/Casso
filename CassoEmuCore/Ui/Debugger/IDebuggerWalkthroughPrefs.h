#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  IDebuggerWalkthroughPrefs
//
//  The user preferences behind the debugger's walkthroughs: whether topics
//  open by themselves, and the keys of the walkthroughs already seen.
//
////////////////////////////////////////////////////////////////////////////////

class IDebuggerWalkthroughPrefs
{
public:
    virtual ~IDebuggerWalkthroughPrefs() = default;

    //  WalkthroughOptOut is set, so no topic opens by itself, whatever
    //  the preferences are.
    virtual bool  AreWalkthroughsOff     () = 0;

    virtual bool  IsAutoWalkthroughs     () = 0;
    virtual void  SetAutoWalkthroughs    (bool isAuto) = 0;
    virtual bool  IsWalkthroughSeen      (const std::string & key) = 0;
    virtual void  MarkWalkthroughSeen    (const std::string & key) = 0;
    virtual void  ClearWalkthroughsSeen  () = 0;
};
