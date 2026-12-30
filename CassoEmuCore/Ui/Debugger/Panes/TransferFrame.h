#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TransferContext
//
//  What the frames before it determine about a frame of a file transfer: the
//  protocol, and what isn't in its bytes.
//
////////////////////////////////////////////////////////////////////////////////

struct TransferContext
{
    enum class Kind : Byte
    {
        Xmodem,          // a block of XMODEM or of a protocol made from it
        ZmodemHeader,
        ZmodemData,
        Kermit,
    };

    enum class Modem : Byte
    {
        Xmodem,
        Ymodem,
        YmodemG,
        Sealink,
        Telink,
        Wxmodem,
    };

    Kind      kind       = Kind::Xmodem;

    //  An XMODEM block's: whether the ones before it had a CRC or a checksum,
    //  neither for the first, and whether it is a block 0 with a file's name
    //  and not file data.
    Modem     modem      = Modem::Xmodem;
    bool      isCrc      = false;
    bool      isChecksum = false;
    bool      isHeader   = false;

    //  ZMODEM data's: the header it follows, and where in the file it is.
    Byte      headerType = 0;
    bool      isCrc32    = false;
    uint32_t  offset     = 0;

    //  A Kermit packet's: the check type agreed on, '1' to '3' or 'B', or 0
    //  when the log has no start of the transfer, and the prefix characters.
    char      check      = 0;
    char      quote      = '#';
    char      repeat     = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ITransferFrame
//
//  A frame of a file transfer, a byte at a time: a block, a header, or a packet.
//
////////////////////////////////////////////////////////////////////////////////

class ITransferFrame
{
public:
    enum class Status : Byte
    {
        None,       // the bytes aren't a frame
        Partial,
        Whole,
    };

    //  Which part of a frame a byte is.
    enum class Part : Byte
    {
        None,           // outside a frame, or after its last part
        Sync,           // a SYN before a block
        Soh,
        Stx,
        Start,          // the asterisks, ZDLE, and format that begin a ZMODEM header
        Length,
        Number,         // a block's number
        Complement,     // the number again with its bits inverted
        Sequence,       // a packet's number
        Type,
        HeaderCheck,    // a check of a long packet's length
        Position,       // an offset in the file
        Flags,
        Data,
        End,            // the code that ends a run of data
        Checksum,
        Crc,
        LineEnd,        // after a packet or a header
        Xon,            // after the line end
    };

    virtual ~ITransferFrame() = default;

    virtual Status       Add       (Byte value) = 0;

    //  The part the last byte added is in.
    virtual Part         GetPart   () const = 0;

    //  A byte that may follow the frame's last one and is part of its row,
    //  such as a line end. IsEnded is whether there can be no more of them.
    virtual bool         IsTail    (Byte value) const { (void) value; return false; }
    virtual bool         IsEnded   () const { return true; }

    //  A byte that can only be the start of another frame, after some of this
    //  one was lost.
    virtual bool         IsRestart (Byte value) const { (void) value; return false; }

    virtual std::string  Format    () const = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TransferFrame
//
////////////////////////////////////////////////////////////////////////////////

class TransferFrame
{
public:
    static std::unique_ptr<ITransferFrame>  Make         (const TransferContext & context);

    //  A frame's row, from its bytes so far.
    static std::string                      Format       (const TransferContext & context, std::span<const Byte> bytes);

    //  The part each byte of a frame is in.
    static std::vector<ITransferFrame::Part>  GetParts (const TransferContext & context, std::span<const Byte> bytes);

    //  The row of bytes between frames: an acknowledgment, a cancel, or
    //  MODEM7's file name. Empty for any others.
    static std::string                      FormatReply  (std::span<const Byte> bytes);

    //  "checksum good", "CRC bad".
    static std::string                      FormatCheck  (bool isCrc, bool isGood);

    //  The name and size a YMODEM block 0 or a ZMODEM ZFILE has: the name and
    //  a zero, then the size in decimal, which can be left out. False when
    //  the bytes are something else.
    static bool                             TryParseFile (std::span<const Byte> data, std::string & outFile);

    //  "HELLO.BAS, 1234 bytes".
    static std::string                      FormatFile   (const std::string & name, uint32_t size);

private:
    static const char                     * GetReplyName  (Byte value);
    static std::string                      FormatModem7  (std::span<const Byte> bytes);
    static std::string                      FormatReplies (std::span<const Byte> bytes);
};
