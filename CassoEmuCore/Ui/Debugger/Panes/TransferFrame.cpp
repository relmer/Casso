#include "Pch.h"

#include "Ui/Debugger/Panes/TransferFrame.h"

#include "Ui/Debugger/Panes/KermitPacket.h"
#include "Ui/Debugger/Panes/XmodemFrame.h"
#include "Ui/Debugger/Panes/ZmodemData.h"
#include "Ui/Debugger/Panes/ZmodemHeader.h"





static constexpr Byte  s_kTransferEot = 0x04;
static constexpr Byte  s_kTransferAck = 0x06;
static constexpr Byte  s_kTransferNak = 0x15;
static constexpr Byte  s_kTransferCan = 0x18;





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::Make
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<ITransferFrame> TransferFrame::Make (const TransferContext & context)
{
    switch (context.kind)
    {
    case TransferContext::Kind::ZmodemHeader: return std::make_unique<ZmodemHeader> ();
    case TransferContext::Kind::ZmodemData:   return std::make_unique<ZmodemData>   (context);
    case TransferContext::Kind::Kermit:       return std::make_unique<KermitPacket> (context);
    default:                                  return std::make_unique<XmodemFrame>  (context);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string TransferFrame::Format (
    const TransferContext  & context,
    std::span<const Byte>    bytes)
{
    std::unique_ptr<ITransferFrame>  frame  = Make (context);
    ITransferFrame::Status           status = ITransferFrame::Status::Partial;



    for (Byte value : bytes)
    {
        if (status != ITransferFrame::Status::Partial)
        {
            break;
        }

        status = frame->Add (value);
    }

    return (status == ITransferFrame::Status::None) ? std::string() : frame->Format();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::GetParts
//
//  A Kermit packet's check has one to three characters, and with no start of the
//  transfer in the log, only the whole packet determines how many. A ZDLE can
//  begin a byte of the data or the code that ends it, and only the byte after
//  it determines which.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ITransferFrame::Part> TransferFrame::GetParts (
    const TransferContext  & context,
    std::span<const Byte>    bytes)
{
    TransferContext                    found  = context;
    std::unique_ptr<ITransferFrame>    frame  = Make (context);
    std::vector<ITransferFrame::Part>  parts;
    ITransferFrame::Status             status = ITransferFrame::Status::Partial;



    if (context.kind == TransferContext::Kind::Kermit && context.check == 0)
    {
        for (size_t i = 0; i < bytes.size() && status == ITransferFrame::Status::Partial; i++)
        {
            status = frame->Add (bytes[i]);
        }

        found.check = (status == ITransferFrame::Status::Whole) ? static_cast<const KermitPacket &> (*frame).GetCheckType() : (char) 0;
        frame       = Make (found);
    }

    for (Byte value : bytes)
    {
        (void) frame->Add (value);
        parts.push_back (frame->GetPart());

        if (parts.back() == ITransferFrame::Part::End && parts.size() > 1)
        {
            parts[parts.size() - 2] = ITransferFrame::Part::End;
        }
    }

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::FormatCheck
//
////////////////////////////////////////////////////////////////////////////////

std::string TransferFrame::FormatCheck (
    bool  isCrc,
    bool  isGood)
{
    return std::format ("{} {}", isCrc ? "CRC" : "checksum", isGood ? "good" : "bad");
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::FormatFile
//
////////////////////////////////////////////////////////////////////////////////

std::string TransferFrame::FormatFile (
    const std::string  & name,
    uint32_t             size)
{
    return std::format ("{}, {} byte{}", name, size, (size == 1) ? "" : "s");
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::TryParseFile
//
////////////////////////////////////////////////////////////////////////////////

bool TransferFrame::TryParseFile (
    std::span<const Byte>    data,
    std::string            & outFile)
{
    constexpr Byte  kFirstPrintable = 0x20;
    constexpr Byte  kLastPrintable  = 0x7E;
    auto            isPrintable     = [] (Byte value) { return value >= kFirstPrintable && value <= kLastPrintable; };
    auto            isDigit         = [] (Byte value) { return value >= '0' && value <= '9'; };
    auto            nameEnd         = std::ranges::find (data, (Byte) 0);
    auto            sizeEnd         = nameEnd;
    std::string     name;
    uint32_t        size            = 0;



    outFile.clear();

    if (nameEnd == data.begin() || nameEnd == data.end() || !std::all_of (data.begin(), nameEnd, isPrintable))
    {
        return false;
    }

    name.assign (data.begin(), nameEnd);
    nameEnd++;
    sizeEnd = std::find_if_not (nameEnd, data.end(), isDigit);

    if (nameEnd == sizeEnd)
    {
        outFile = name;
        return nameEnd == data.end() || *nameEnd == 0;
    }

    for (auto at = nameEnd; at != sizeEnd; at++)
    {
        size = size * 10 + (*at - '0');
    }

    outFile = FormatFile (name, size);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::GetReplyName
//
////////////////////////////////////////////////////////////////////////////////

const char * TransferFrame::GetReplyName (Byte value)
{
    switch (value)
    {
    case s_kTransferEot: return "EOT";
    case s_kTransferAck: return "ACK";
    case s_kTransferNak: return "NAK";
    case s_kTransferCan: return "CAN";
    default:             return nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::FormatReplies
//
//  An acknowledgment and the C or G that requests the next block or file, or
//  two acknowledgments with only an EOT from the other end between them.
//
////////////////////////////////////////////////////////////////////////////////

std::string TransferFrame::FormatReplies (std::span<const Byte> bytes)
{
    std::string   text;
    const char  * reply = nullptr;



    for (Byte value : bytes)
    {
        reply = GetReplyName (value);

        if (reply == nullptr && value != 'C' && value != 'G')
        {
            return std::string();
        }

        text += text.empty() ? "" : ", ";
        text += (reply != nullptr) ? std::string (reply) : std::string (1, (char) value);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::FormatReply
//
//  SEAlink's ACK and NAK have the block's number and its complement after them,
//  and WXMODEM's have the low two bits of the number.
//
////////////////////////////////////////////////////////////////////////////////

std::string TransferFrame::FormatReply (std::span<const Byte> bytes)
{
    constexpr size_t  kSealinkBytes = 3;
    constexpr size_t  kWxmodemBytes = 2;
    constexpr size_t  kLeastCancels = 2;
    constexpr size_t  kMaxReplies   = 4;
    constexpr Byte    kNumberMask   = 0x03;
    constexpr Byte    kBackspace    = 0x08;
    const char      * reply         = nullptr;
    size_t            cancels       = 0;
    bool              isAnswer      = false;



    if (bytes.empty())
    {
        return std::string();
    }

    reply = GetReplyName (bytes.front());

    if (bytes.size() == 1)
    {
        return (reply != nullptr) ? reply : "";
    }

    isAnswer = bytes.front() == s_kTransferAck || bytes.front() == s_kTransferNak;

    if (isAnswer && bytes.size() == kSealinkBytes && (Byte) (bytes[1] ^ bytes[2]) == 0xFF)
    {
        return std::format ("{} block {}", reply, bytes[1]);
    }

    if (isAnswer && bytes.size() == kWxmodemBytes && bytes[1] <= kNumberMask)
    {
        return std::format ("{} {}", reply, bytes[1]);
    }

    cancels = (size_t) (std::ranges::find_if (bytes, [] (Byte value) { return value != s_kTransferCan; }) - bytes.begin());

    if (cancels >= kLeastCancels && std::ranges::all_of (bytes.subspan (cancels), [] (Byte value) { return value == kBackspace; }))
    {
        return "Transfer canceled";
    }

    return (isAnswer && bytes.size() <= kMaxReplies) ? FormatReplies (bytes) : FormatModem7 (bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame::FormatModem7
//
//  MODEM7 sends a file's name before its XMODEM blocks: eight characters and
//  three more with no period between them, then a SUB. The receiver acknowledges
//  each one, and the sender sends an ACK before and after them.
//
////////////////////////////////////////////////////////////////////////////////

std::string TransferFrame::FormatModem7 (std::span<const Byte> bytes)
{
    constexpr size_t  kNameBytes      = 8;
    constexpr size_t  kAllBytes       = 11;
    constexpr Byte    kSub            = 0x1A;
    constexpr Byte    kCharacterMask  = 0x7F;
    constexpr Byte    kFirstPrintable = 0x20;
    constexpr Byte    kLastPrintable  = 0x7E;
    std::string       name;
    std::string       type;
    auto              trim            = [] (std::string & text) { text.erase (text.find_last_not_of (' ') + 1); };



    while (!bytes.empty() && bytes.front() == s_kTransferAck)
    {
        bytes = bytes.subspan (1);
    }

    while (!bytes.empty() && bytes.back() == s_kTransferAck)
    {
        bytes = bytes.first (bytes.size() - 1);
    }

    if (bytes.size() != kAllBytes + 1 || bytes.back() != kSub)
    {
        return std::string();
    }

    for (size_t i = 0; i < kAllBytes; i++)
    {
        Byte  character = (Byte) (bytes[i] & kCharacterMask);

        if (character < kFirstPrintable || character > kLastPrintable)
        {
            return std::string();
        }

        ((i < kNameBytes) ? name : type) += (char) character;
    }

    trim (name);
    trim (type);

    return name.empty() ? std::string() : std::format ("MODEM7 file {}{}{}", name, type.empty() ? "" : ".", type);
}
