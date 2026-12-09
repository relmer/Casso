#include "Pch.h"

#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/IDebugExpressionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::Create
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<IBasicProgram> BasicProgramFactory::Create (const IDebugExpressionContext & context, std::string & reason)
{
    auto  peek = [&context] (Word address)
    {
        Byte  value = 0;



        context.TryPeek (address, value);
        return value;
    };



    if (BasicStopMonitor::IsApplesoftVisible (context))
    {
        return std::make_unique<ApplesoftProgram> (peek);
    }

    reason = "Applesoft is not in memory: the $D000 bank has other code.";
    return nullptr;
}
