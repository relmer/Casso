#include "Pch.h"

#include "Debugger/Channel/InstanceLister.h"

#include "Core/JsonParser.h"
#include "Core/JsonValue.h"
#include "Debugger/Channel/IInstanceDirectory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InstanceLister::List
//
//  Replies other than the hello -- a notification the instance happened to
//  send first -- are read past, bounded by the same timeout, so an instance
//  that is busy talking is still listed.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ListedInstance> InstanceLister::List (IInstanceDirectory & directory, DWORD helloTimeoutMs, const Clock & clock)
{
    std::vector<ListedInstance>  listed;



    for (uint32_t processId : directory.ListProcessIds())
    {
        std::unique_ptr<IChannelClient>  client   = directory.Connect (processId);
        ListedInstance                   instance;
        std::string                      record;
        ULONGLONG                        deadline = clock() + helloTimeoutMs;
        ULONGLONG                        now      = 0;
        bool                             answered = false;



        if (client == nullptr)
        {
            continue;
        }

        if (!client->WriteLine (R"({"type":"hello","id":1,"protocol":1})"))
        {
            continue;
        }

        //  The tick is read once per pass: read again for the wait, it could
        //  pass the deadline after the test and wrap the difference.
        for (now = clock(); !answered && now < deadline; now = clock())
        {
            if (!client->ReadLine (record, (DWORD) (deadline - now)))
            {
                break;
            }

            answered = TryParseHello (record, instance);
        }

        if (answered)
        {
            listed.push_back (std::move (instance));
        }
    }

    return listed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstanceLister::FormatJson
//
//  Each instance's hello record, one per line, as the channel sent it.
//
////////////////////////////////////////////////////////////////////////////////

std::string InstanceLister::FormatJson (const std::vector<ListedInstance> & instances)
{
    std::string  output;



    for (const ListedInstance & instance : instances)
    {
        output += instance.record + "\n";
    }

    return output;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstanceLister::TryParseHello
//
////////////////////////////////////////////////////////////////////////////////

bool InstanceLister::TryParseHello (const std::string & record, ListedInstance & instance)
{
    JsonValue          value;
    JsonParseError     error;
    HRESULT            hr     = JsonParser::Parse (record, value, error);
    std::string        type;
    uint32_t           pid    = 0;
    const JsonValue  * disks  = nullptr;



    if (FAILED (hr) || !value.HasString ("type", type) || type != "hello" || !value.HasUint32 ("pid", pid))
    {
        return false;
    }

    instance           = ListedInstance();
    instance.processId = pid;
    instance.record    = record;

    //  Both are optional: an instance started with no title label has none.
    if (!value.HasString ("title", instance.title))
    {
        instance.title.clear();
    }

    if (!value.HasString ("machine", instance.machine))
    {
        instance.machine.clear();
    }

    if (value.HasArray ("disks", disks))
    {
        for (size_t i = 0; i < disks->GetArraySize(); i++)
        {
            const JsonValue  & entry = disks->GetArrayElement (i);
            ChannelDisk        disk;
            std::string        path;



            if (!entry.HasInt ("slot", disk.slot) || !entry.HasInt ("drive", disk.drive))
            {
                continue;
            }

            if (entry.HasString ("path", path))
            {
                disk.path = path;
            }

            instance.disks.push_back (disk);
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstanceLister::Format
//
//  Tab-separated, so a title or a path containing spaces stays one field and
//  a script can split the rows without guessing at column widths.
//
////////////////////////////////////////////////////////////////////////////////

std::string InstanceLister::Format (const std::vector<ListedInstance> & instances)
{
    std::string  output = "pid\ttitle\tmachine\tdisk1\tdisk2\tother-disks\n";



    for (const ListedInstance & instance : instances)
    {
        int   mainSlot = instance.disks.empty() ? 0 : instance.disks.front().slot;
        auto  field    = [] (const std::string & text) { return text.empty() ? std::string ("-") : text; };
        auto  disk     = [&] (int drive)
        {
            for (const ChannelDisk & each : instance.disks)
            {
                if (each.slot == mainSlot && each.drive == drive)
                {
                    return field (each.path.value_or (std::string()));
                }
            }

            return std::string ("-");
        };

        output += std::format ("{}\t{}\t{}\t{}\t{}\t{}\n",
                               instance.processId, field (instance.title), field (instance.machine), disk (1), disk (2),
                               field (FormatOtherDisks (instance.disks, mainSlot)));
    }

    return output;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstanceLister::FormatOtherDisks
//
//  The disks in the cards other than the main one, as in "S5,D1 C:\b.dsk",
//  with a semicolon between two. An empty drive is not listed.
//
////////////////////////////////////////////////////////////////////////////////

std::string InstanceLister::FormatOtherDisks (const std::vector<ChannelDisk> & disks, int mainSlot)
{
    std::string  text;



    for (const ChannelDisk & disk : disks)
    {
        if (disk.slot != mainSlot && disk.path.has_value())
        {
            text += std::format ("{}S{},D{} {}", text.empty() ? "" : "; ", disk.slot, disk.drive, *disk.path);
        }
    }

    return text;
}
