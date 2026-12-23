#pragma once

#include "Pch.h"

#include "Seams/InProcessByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HayesModem
//
//  A Hayes modem on the Apple's serial line. In command state each byte from
//  the Apple is echoed and added to the command, Return ends the command, a
//  command that starts with ATDT is the dial and CONNECT is sent, and any
//  other AT command is sent OK. After CONNECT the line is the PC's stream.
//
////////////////////////////////////////////////////////////////////////////////

struct HayesModem
{
    static constexpr const char *  kConnect        = "\r\nCONNECT 9600\r\n";
    static constexpr const char *  kOk             = "\r\nOK\r\n";
    static constexpr Byte          kBackspace      = 0x08;
    static constexpr Byte          kReturn         = 0x0D;
    static constexpr Byte          kAsciiMask      = 0x7F;
    static constexpr Byte          kFirstPrintable = 0x20;

    std::shared_ptr<InProcessByteStream>  line;
    std::string                           command;
    std::string                           dialed;
    std::string                           received;
    bool                                  isConnected = false;

    void  Send (const char * text)
    {
        line->Write (reinterpret_cast<const Byte *> (text), strlen (text));
    }

    void  OnByte (Byte b)
    {
        char  ch = (char) (b & kAsciiMask);



        received += ch;
        line->Write (&b, 1);

        if (ch == (char) kReturn)
        {
            if (command.starts_with ("ATDT"))
            {
                dialed      = command;
                isConnected = true;
                Send (kConnect);
            }
            else if (command.starts_with ("AT"))
            {
                Send (kOk);
            }

            command.clear();
        }
        else if (ch == (char) kBackspace && !command.empty())
        {
            command.pop_back();
        }
        else if (ch >= (char) kFirstPrintable)
        {
            command += ch;
        }
    }

    //  Takes each byte the Apple sent, a byte at a time, until CONNECT.
    void  Pump()
    {
        Byte     b   = 0;
        size_t   got = 0;
        HRESULT  hr  = S_OK;



        while (!isConnected && line->GetReadableCount() > 0)
        {
            hr = line->Read (&b, 1, 0, got);

            if (SUCCEEDED (hr) && got == 1)
            {
                OnByte (b);
            }
        }
    }

    //  Calls `runStep`, which runs the Apple for a while, until CONNECT or
    //  `maxSteps` calls.
    void  RunUntilConnected (const std::function<void()> & runStep, uint64_t maxSteps)
    {
        Pump();

        for (uint64_t step = 0; !isConnected && step < maxSteps; step++)
        {
            runStep();
            Pump();
        }
    }
};
