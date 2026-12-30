#include "Pch.h"

#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Debugger/IDebugExpressionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::Create
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<IBasicProgram> BasicProgramFactory::Create (const IDebugExpressionContext & context, std::string & reason)
{
    auto  peekBank = [&context] (Byte bank, Word address, Byte & value) { return context.TryPeekBank (bank, address, value); };
    auto  peek     = [&context] (Word address)
    {
        Byte  value = 0;



        context.TryPeek (address, value);
        return value;
    };



    if (IsBusinessBasicMachine (context))
    {
        if (BusinessBasicProgram::IsPresent (peek) || BusinessBasicProgram::IsPresentInBank (peekBank))
        {
            return std::make_unique<BusinessBasicProgram> (peek, peekBank);
        }

        reason = kUnsupportedRelease;
        return nullptr;
    }

    if (BasicStopMonitor::IsApplesoftVisible (context))
    {
        return std::make_unique<ApplesoftProgram> (peek);
    }

    reason = kNoApplesoft;
    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::IsBusinessBasicMachine
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramFactory::IsBusinessBasicMachine (const IDebugExpressionContext & context)
{
    Byte  probe = 0;



    return context.TryPeekBank (IDebugExpressionContext::kSystemBank, 0, probe) && !context.IsApple2Emulation();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::HasApplesoft
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramFactory::HasApplesoft (const IDebugExpressionContext & context, const IDebugTarget & target)
{
    return BasicStopMonitor::IsApplesoftVisible (context) || BasicStopMonitor::IsApplesoftInRom (target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::GetMissingLabel
//
////////////////////////////////////////////////////////////////////////////////

const char * BasicProgramFactory::GetMissingLabel (const std::string & reason)
{
    return (reason == kUnsupportedRelease) ? "no Business BASIC" : "no Applesoft BASIC";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::TryParseReference
//
////////////////////////////////////////////////////////////////////////////////

bool BasicProgramFactory::TryParseReference (const std::string & text, BasicReference & reference)
{
    return ApplesoftProgram::TryParseReference (text, reference) || BusinessBasicProgram::TryParseReference (text, reference);
}
