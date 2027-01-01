#include "Pch.h"

#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Debugger/Basic/BusinessBasicRelease.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/IDebugExpressionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::Create
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<IBasicProgram> BasicProgramFactory::Create (const IDebugExpressionContext & context, std::string & reason)
{
    std::unique_ptr<IBasicProgram>  program;



    if (IsBusinessBasicMachine (context))
    {
        program = CreateBusinessBasic (context);
        reason  = (program == nullptr) ? kNoBusinessBasic : "";
        return program;
    }

    if (BasicStopMonitor::IsApplesoftVisible (context))
    {
        return std::make_unique<ApplesoftProgram> (MakePeek (context));
    }

    reason = kNoApplesoft;
    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::CreateBusinessBasic
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<BusinessBasicProgram> BasicProgramFactory::CreateBusinessBasic (const IDebugExpressionContext & context)
{
    return CreateIfPresent (MakePeek (context), [&context] (Byte bank, Word address, Byte & value) { return context.TryPeekBank (bank, address, value); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::CreateBusinessBasic
//
//  A bank's first byte is at $2000 of the 64K view.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<BusinessBasicProgram> BasicProgramFactory::CreateBusinessBasic (const DebugMemoryView & view)
{
    auto  peek     = [&view] (Word address)
    {
        Byte  value = 0;



        view.TryPeek (address, value);
        return value;
    };
    auto  peekBank = [&view] (Byte bank, Word address, Byte & value)
    {
        DebugAddress  at = (bank == BusinessBasicProgram::kSystemBank) ? DebugAddress::MakeSystem (address)
                                                                       : DebugAddress::MakeBank   (bank, (Word) (DebugAddress::kFirstBanked + address));



        return view.TryPeek (at, value);
    };



    return CreateIfPresent (peek, peekBank);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::CreateIfPresent
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<BusinessBasicProgram> BasicProgramFactory::CreateIfPresent (BusinessBasicProgram::PeekView view, BusinessBasicProgram::PeekBank bank)
{
    const BusinessBasicRelease  * release = BusinessBasicProgram::FindRelease (view, bank);



    if (release == nullptr)
    {
        return nullptr;
    }

    return std::make_unique<BusinessBasicProgram> (*release, std::move (view), std::move (bank));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory::MakePeek
//
////////////////////////////////////////////////////////////////////////////////

std::function<Byte (Word)> BasicProgramFactory::MakePeek (const IDebugExpressionContext & context)
{
    return [&context] (Word address)
    {
        Byte  value = 0;



        context.TryPeek (address, value);
        return value;
    };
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
    return (reason == kNoBusinessBasic) ? "no Business BASIC" : "no Applesoft BASIC";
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
