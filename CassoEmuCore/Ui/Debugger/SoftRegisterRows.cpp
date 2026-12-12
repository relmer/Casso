#include "Pch.h"

#include "Ui/Debugger/SoftRegisterRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterRows::AddRows
//
////////////////////////////////////////////////////////////////////////////////

void SoftRegisterRows::AddRows (const CSoftRegisters::Bytes & bytes, std::vector<DebuggerViewSnapshot::RegisterRow> & rows)
{
    for (size_t i = 0; i < CSoftRegisters::kRcCount; i++)
    {
        rows.push_back ({ std::format ("RC{}", i), std::format ("{:02X}", bytes[i]) });
    }

    for (size_t i = 0; i < CSoftRegisters::kRsCount; i++)
    {
        rows.push_back ({ std::format ("RS{}", i), std::format ("{:04X}", CSoftRegisters::GetPair (bytes, i)), (i == 0) ? kpszSoftStackPointerLabel : "" });
    }
}
