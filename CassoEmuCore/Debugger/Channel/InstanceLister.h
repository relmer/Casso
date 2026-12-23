#pragma once

#include "Debugger/Channel/ChannelProtocol.h"

class IInstanceDirectory;





////////////////////////////////////////////////////////////////////////////////
//
//  ListedInstance
//
//  One running Casso as its handshake described it.
//
////////////////////////////////////////////////////////////////////////////////

struct ListedInstance
{
    uint32_t                  processId = 0;
    std::string               title;
    std::string               machine;
    std::vector<ChannelDisk>  disks;

    //  The hello record as the instance sent it, for --list --json.
    std::string               record;
};





////////////////////////////////////////////////////////////////////////////////
//
//  InstanceLister
//
//  What `CassoCli debug --list` prints: every instance that answers `hello`.
//
//  AN INSTANCE THAT DOES NOT ANSWER IS LEFT OUT RATHER THAN LISTED AS UNKNOWN.
//  One that refuses the connection belongs to another user and cannot be
//  attached to, and one that connects but never replies cannot be debugged
//  either; listing either would offer the reader a process id `--attach`
//  would then fail on.
//
////////////////////////////////////////////////////////////////////////////////

class InstanceLister
{
public:
    //  How long each instance has to answer `hello`, timed by the clock, the
    //  system's unless a test sets one.
    static constexpr DWORD  kHelloTimeoutMs = 2000;

    using Clock = std::function<ULONGLONG()>;

    static std::vector<ListedInstance>  List   (IInstanceDirectory & directory, DWORD helloTimeoutMs = kHelloTimeoutMs, const Clock & clock = [] { return GetTickCount64(); });

    //  Columns `pid title machine disk1 disk2 other-disks`, a header then one
    //  row each. The first two disks are the main Disk II card's, and the
    //  last field lists the second card's. An empty field prints as `-`, so
    //  every row has every field.
    static std::string  Format     (const std::vector<ListedInstance> & instances);
    static std::string  FormatJson (const std::vector<ListedInstance> & instances);

    //  The handshake reply read back into an instance. False for anything that
    //  is not a hello record.
    static bool  TryParseHello (const std::string & record, ListedInstance & instance);

private:
    static std::string  FormatOtherDisks (const std::vector<ChannelDisk> & disks, int mainSlot);
};
