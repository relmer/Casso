#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/TransferFrame.h"

class KermitPacket;
class XmodemFrame;
class ZmodemData;
class ZmodemHeader;





////////////////////////////////////////////////////////////////////////////////
//
//  TransferTracker
//
//  The file transfers on the serial ports, followed from frame to frame: which
//  protocol a port's blocks are for, whether data comes next in ZMODEM and where
//  in the file, and the check a pair of Kermits agreed on. Each frame's context
//  is worked out from it as the frame begins, and again at its last byte.
//
////////////////////////////////////////////////////////////////////////////////

class TransferTracker
{
public:
    using Context = TransferContext;

    //  The context of a frame that a byte starts, or none.
    std::optional<Context>  Begin        (Byte port, bool isSent, Byte value) const;

    //  A ZMODEM header's, or a Kermit packet's.
    Context                 MakeContext  (Byte port, Context::Kind kind) const;

    //  A frame's last byte is there. A frame of a kind found by its bytes can
    //  change its context.
    void                    Finish       (Byte port, bool isSent, const ITransferFrame & frame, Context & ioContext);

    //  The bytes turned out not to be a frame.
    void                    Fail         (Byte port, bool isSent);

    //  A byte outside a frame: a reply, or the end of a file.
    void                    AddOther     (Byte port, bool isSent, Byte value);

    //  Whether ZMODEM's receiver sent a header that ends the data it is being
    //  sent, so one can follow in the middle of a run.
    bool                    IsDataEnding (Byte port, bool isSent) const;

    //  The bytes in an ACK or NAK to the blocks the other end is sending: more
    //  than one when it has the block's number.
    size_t                  GetReplySize (Byte port, bool isSent) const;

    void                    Clear        () { m_ports.clear(); }
    void                    Clear        (Byte port) { m_ports.erase (port); }

private:
    struct Side
    {
        //  XMODEM and the protocols made from it.
        Context::Modem  modem      = Context::Modem::Xmodem;
        int             lastBlock  = -1;
        bool            hasEnded   = false;    // an EOT since the last block
        Byte            lastOther  = 0;        // the last byte outside a frame
        bool            isHeader   = false;    // the last block had a file's name
        size_t          cancels    = 0;        // CANs one after another

        //  ZMODEM.
        bool            hasData    = false;    // data comes next
        bool            isEnding   = false;
        Byte            headerType = 0;
        bool            isCrc32    = false;
        uint32_t        offset     = 0;
    };

    struct Port
    {
        std::array<Side, 2>         sides;     // received and sent
        std::optional<bool>         isCrc;     // of the last block, not a checksum

        //  Kermit: what the first packet offered until it is acknowledged,
        //  and what was agreed on.
        std::optional<std::string>  offer;
        int                         offerSequence = 0;
        bool                        isOfferSent   = false;
        bool                        isEnding      = false;
        char                        check         = 0;
        char                        quote         = '#';
        char                        repeat        = 0;
    };

    const Port *  Find          (Byte port) const;

    static void   FinishBlock   (Port & port, bool isSent, const XmodemFrame & frame, Context & ioContext);
    static void   FinishHeader  (Port & port, bool isSent, const ZmodemHeader & header);
    static void   FinishData    (Port & port, bool isSent, const ZmodemData & data);
    static void   FinishPacket  (Port & port, bool isSent, const KermitPacket & packet);

    std::map<Byte, Port>  m_ports;
};
