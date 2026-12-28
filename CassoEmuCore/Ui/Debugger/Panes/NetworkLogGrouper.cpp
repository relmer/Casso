#include "Pch.h"

#include "Ui/Debugger/Panes/NetworkLogGrouper.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/IoEventLog.h"
#include "Ui/Debugger/Panes/CommLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t NetworkLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const IoEvent  & event     = rows[index].event;
    bool             isWrite   = event.kind == IoEventKind::NetworkRegister;
    bool             isCommand = event.kind == IoEventKind::NetworkCommand;
    bool             isNext    = m_run.has_value() && m_run->socket == event.chip && event.cycle <= m_run->lastCycle + kMaxGap;
    size_t           first     = (isNext && (isWrite || isCommand)) ? m_run->first : index;



    if (!isWrite)
    {
        m_run.reset();
        return first;
    }

    m_run = Run { first, event.chip, event.cycle };

    return first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkLogGrouper::FormatWrites
//
//  A register of several bytes is once in the text, with the value its bytes
//  make: an address of four, a port or a count of two, and anything else in
//  hex. A second write to the same byte starts the register again, since it
//  replaces the value.
//
////////////////////////////////////////////////////////////////////////////////

std::string NetworkLogGrouper::FormatWrites (const std::vector<std::pair<uint32_t, Byte>> & writes)
{
    std::vector<Register>  registers;
    std::string            name;
    std::string            text;



    for (const auto & [address, value] : writes)
    {
        name = DeviceEventText::GetNetworkRegister (address);

        if (!name.starts_with ('$') && name.size() > 2 && std::isdigit ((unsigned char) name.back()))
        {
            name.pop_back();
        }

        auto  found = std::ranges::find (registers.rbegin(), registers.rend(), name, &Register::name);

        if (found == registers.rend() || found->bytes.contains (address))
        {
            registers.push_back ({ name, { { address, value } } });
        }
        else
        {
            found->bytes[address] = value;
        }
    }

    for (const auto & [each, byAddress] : registers)
    {
        std::vector<Byte>  bytes;

        for (const auto & [address, value] : byAddress)
        {
            bytes.push_back (value);
        }

        text += text.empty() ? "" : ", ";

        if (bytes.size() == 4)
        {
            text += std::format ("{} = {}.{}.{}.{}", each, bytes[0], bytes[1], bytes[2], bytes[3]);
        }
        else if (bytes.size() == 2 && !each.starts_with ('$'))
        {
            text += std::format ("{} = {}", each, (bytes[0] << 8) | bytes[1]);
        }
        else
        {
            text += each + " = $";

            for (Byte byte : bytes)
            {
                text += std::format ("{:02X}", byte);
            }
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkLogGrouper::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void NetworkLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    std::vector<std::pair<uint32_t, Byte>>  writes;
    std::string                             command;



    for (size_t at = first; at < rows.size(); at = GetNext (at))
    {
        const IoEvent  & event = rows[at].event;

        if (event.kind == IoEventKind::NetworkRegister)
        {
            writes.push_back ({ event.block, event.value });
        }
        else
        {
            command = DeviceEventText::Format (event, {});
        }
    }

    out[CommLogPane::kDirection].text = command.empty() ? L"Registers" : L"Command";
    out[CommLogPane::kText].text      = TextEncoding::NarrowToWide (command.empty() ? FormatWrites (writes) : command);
}
