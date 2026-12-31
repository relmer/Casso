#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGrouper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkLogGrouper
//
//  The writes a program makes to a socket's registers, one after another, as one
//  row with what they set, up to and with the command they are for.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class NetworkLogGrouper : public LogGrouper<IoEvent>
{
public:
    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

protected:
    void    Restart   () override { m_run.reset(); }
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    static constexpr uint64_t  kMaxGap = 20'000;

    struct Run
    {
        size_t    first     = 0;
        Byte      socket    = 0;
        uint64_t  lastCycle = 0;
    };

    struct Register
    {
        std::string               name;
        std::map<uint32_t, Byte>  bytes;     // by address
    };

    static std::string  FormatWrites (const std::vector<std::pair<uint32_t, Byte>> & writes);

    std::optional<Run>  m_run;
};
