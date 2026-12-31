#include "Pch.h"

#include "Ui/Debugger/Panes/TransferTracker.h"

#include "Ui/Debugger/Panes/KermitPacket.h"
#include "Ui/Debugger/Panes/XmodemFrame.h"
#include "Ui/Debugger/Panes/ZmodemData.h"
#include "Ui/Debugger/Panes/ZmodemHeader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::Find
//
////////////////////////////////////////////////////////////////////////////////

const TransferTracker::Port * TransferTracker::Find (Byte port) const
{
    auto  found = m_ports.find (port);



    return (found == m_ports.end()) ? nullptr : &found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::Begin
//
//  An SOH starts a Kermit packet too. The third byte is where the two differ, so
//  it is a block until then.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<TransferTracker::Context> TransferTracker::Begin (
    Byte  port,
    bool  isSent,
    Byte  value) const
{
    const Port  * found = Find (port);
    Context       context;



    if (found != nullptr && found->sides[isSent].hasData)
    {
        context            = MakeContext (port, Context::Kind::ZmodemData);
        context.headerType = found->sides[isSent].headerType;
        context.isCrc32    = found->sides[isSent].isCrc32;
        context.offset     = found->sides[isSent].offset;
        return context;
    }

    if (XmodemFrame::IsStart (value))
    {
        context       = MakeContext (port, Context::Kind::Xmodem);
        context.modem = (found != nullptr) ? found->sides[isSent].modem : Context::Modem::Xmodem;
        return context;
    }

    return KermitPacket::IsStart (value) ? std::optional (MakeContext (port, Context::Kind::Kermit)) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::MakeContext
//
////////////////////////////////////////////////////////////////////////////////

TransferTracker::Context TransferTracker::MakeContext (
    Byte           port,
    Context::Kind  kind) const
{
    const Port  * found = Find (port);
    Context       context;



    context.kind = kind;

    if (found != nullptr)
    {
        context.isCrc      = found->isCrc == true;
        context.isChecksum = found->isCrc == false;
        context.check      = found->check;
        context.quote      = found->quote;
        context.repeat     = found->repeat;
    }

    return context;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::Finish
//
////////////////////////////////////////////////////////////////////////////////

void TransferTracker::Finish (
    Byte                    port,
    bool                    isSent,
    const ITransferFrame  & frame,
    Context               & ioContext)
{
    Port  & state = m_ports[port];



    state.sides[isSent].cancels   = 0;
    state.sides[isSent].lastOther = 0;

    switch (ioContext.kind)
    {
    case Context::Kind::Xmodem:       FinishBlock  (state, isSent, static_cast<const XmodemFrame &>  (frame), ioContext); break;
    case Context::Kind::ZmodemHeader: FinishHeader (state, isSent, static_cast<const ZmodemHeader &> (frame));            break;
    case Context::Kind::ZmodemData:   FinishData   (state, isSent, static_cast<const ZmodemData &>   (frame));            break;
    case Context::Kind::Kermit:       FinishPacket (state, isSent, static_cast<const KermitPacket &> (frame));            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::FinishBlock
//
//  Block 0 is a file's name before the file, and data after block 255. One
//  sent again is what it was the first time. A block after an EOT with no
//  block 0 before it is the start of an XMODEM transfer. YMODEM-G's receiver
//  requests a file with a G.
//
////////////////////////////////////////////////////////////////////////////////

void TransferTracker::FinishBlock (
    Port               & port,
    bool                 isSent,
    const XmodemFrame  & frame,
    Context            & ioContext)
{
    constexpr int   kLastNumber = 255;
    Side          & side        = port.sides[isSent];
    bool            isData      = side.lastBlock == kLastNumber || (side.lastBlock == 0 && !side.isHeader);
    bool            isFirst     = frame.GetNumber() == 0 && (side.hasEnded || !isData);
    bool            isBatch     = side.modem == Context::Modem::Ymodem || side.modem == Context::Modem::YmodemG;
    bool            isEmpty     = std::ranges::all_of (frame.GetData(), [] (Byte value) { return value == 0; });
    std::string     file;



    if (frame.IsWxmodem())
    {
        side.modem = Context::Modem::Wxmodem;
    }
    else if (isFirst && XmodemFrame::TryParseLinkFile (frame.GetData(), file))
    {
        side.modem         = frame.IsTelink() ? Context::Modem::Telink : Context::Modem::Sealink;
        ioContext.isHeader = true;
    }
    else if (isFirst && TransferFrame::TryParseFile (frame.GetData(), file))
    {
        side.modem         = (port.sides[!isSent].lastOther == 'G') ? Context::Modem::YmodemG : Context::Modem::Ymodem;
        ioContext.isHeader = true;
    }
    else if (isFirst && isBatch && isEmpty)
    {
        ioContext.isHeader = true;
    }
    else if (side.hasEnded)
    {
        side.modem = Context::Modem::Xmodem;
    }

    ioContext.modem = side.modem;
    side.lastBlock  = frame.GetNumber();
    side.hasEnded   = false;
    side.isHeader   = ioContext.isHeader;

    //  Telink's block 0 has a checksum whatever the rest have.
    if (!frame.IsTelink())
    {
        port.isCrc = frame.HasCrc();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::FinishHeader
//
//  A header the receiver sends that is not a ZACK ends the data being sent to
//  it: most are a ZRPOS, for a part of the file sent again.
//
////////////////////////////////////////////////////////////////////////////////

void TransferTracker::FinishHeader (
    Port                & port,
    bool                  isSent,
    const ZmodemHeader  & header)
{
    Side  & side = port.sides[isSent];



    side.hasData    = ZmodemHeader::HasData (header.GetType());
    side.isEnding   = false;
    side.headerType = header.GetType();
    side.isCrc32    = header.IsCrc32();
    side.offset     = header.GetPosition();

    if (header.GetType() != ZmodemHeader::kAck)
    {
        port.sides[!isSent].isEnding = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::FinishData
//
////////////////////////////////////////////////////////////////////////////////

void TransferTracker::FinishData (
    Port              & port,
    bool                isSent,
    const ZmodemData  & data)
{
    Side  & side = port.sides[isSent];



    side.offset  += (uint32_t) data.GetSize();
    side.hasData  = data.HasMore();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::FinishPacket
//
//  A transfer's first packet offers a check type and prefixes, and its
//  acknowledgment has the other end's. A check type both ends have is used from
//  then on, and a check of one character otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void TransferTracker::FinishPacket (
    Port                & port,
    bool                  isSent,
    const KermitPacket  & packet)
{
    constexpr size_t  kQuoteAt     = 5;
    constexpr size_t  kCheckAt     = 7;
    constexpr size_t  kRepeatAt    = 8;
    char              type         = packet.GetType();
    std::string       data         = packet.GetData();
    std::string       offer        = port.offer.value_or (std::string());
    auto              getParameter = [] (const std::string & text, size_t at) { return (at < text.size()) ? text[at] : ' '; };
    char              check        = getParameter (offer, kCheckAt);
    char              repeat       = getParameter (offer, kRepeatAt);
    bool              isAgreed     = false;



    if (type == 'S')
    {
        port.offer         = data;
        port.offerSequence = packet.GetSequence();
        port.isOfferSent   = isSent;
        port.isEnding      = false;
        port.check         = '1';
        port.quote         = (getParameter (data, kQuoteAt) == ' ') ? '#' : getParameter (data, kQuoteAt);
        port.repeat        = 0;
    }
    else if (type == 'Y' && port.offer.has_value() && isSent != port.isOfferSent && packet.GetSequence() == port.offerSequence)
    {
        isAgreed    = check == getParameter (data, kCheckAt) && (check == '2' || check == '3' || check == 'B');
        port.check  = isAgreed ? check : '1';
        port.repeat = (repeat > ' ' && repeat == getParameter (data, kRepeatAt)) ? repeat : 0;
        port.offer.reset();
    }
    else if (type == 'B' || type == 'E')
    {
        port.isEnding = true;
        port.check    = (type == 'E') ? '1' : port.check;
    }
    else if (type == 'Y' && port.isEnding)
    {
        port.isEnding = false;
        port.check    = '1';
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::Fail
//
////////////////////////////////////////////////////////////////////////////////

void TransferTracker::Fail (
    Byte  port,
    bool  isSent)
{
    m_ports[port].sides[isSent].hasData = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::AddOther
//
//  CANs from either end cancel a transfer.
//
////////////////////////////////////////////////////////////////////////////////

void TransferTracker::AddOther (
    Byte  port,
    bool  isSent,
    Byte  value)
{
    constexpr Byte    kEot     = 0x04;
    constexpr Byte    kCan     = 0x18;
    constexpr size_t  kCancels = 2;
    Side            & side     = m_ports[port].sides[isSent];



    side.lastOther = value;
    side.hasEnded  = side.hasEnded || value == kEot;
    side.cancels   = (value == kCan) ? side.cancels + 1 : 0;

    if (side.cancels >= kCancels)
    {
        Clear (port);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::IsDataEnding
//
////////////////////////////////////////////////////////////////////////////////

bool TransferTracker::IsDataEnding (
    Byte  port,
    bool  isSent) const
{
    const Port  * found = Find (port);



    return found != nullptr && found->sides[isSent].isEnding;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker::GetReplySize
//
////////////////////////////////////////////////////////////////////////////////

size_t TransferTracker::GetReplySize (
    Byte  port,
    bool  isSent) const
{
    constexpr size_t  kSealinkBytes = 3;
    constexpr size_t  kWxmodemBytes = 2;
    const Port      * found         = Find (port);
    Context::Modem    modem         = (found != nullptr) ? found->sides[!isSent].modem : Context::Modem::Xmodem;



    switch (modem)
    {
    case Context::Modem::Sealink: return kSealinkBytes;
    case Context::Modem::Wxmodem: return kWxmodemBytes;
    default:                      return 1;
    }
}
