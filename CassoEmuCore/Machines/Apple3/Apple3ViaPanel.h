#pragma once

#include "Pch.h"

#include "Debugger/IDiagnosticsProvider.h"

class Via6522;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ViaPanel
//
//  The debugger panel of one of the Apple ///'s two system VIAs. Each port bit
//  and each interrupt flag is labeled by what the board wires it to, from the
//  hardware map. The panel reads the chip's registers without clearing a flag.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3ViaPanel : public IDiagnosticsProvider
{
public:
    enum class Kind
    {
        D,
        E,
    };

    Apple3ViaPanel (const Via6522 & via, Kind kind);

    std::string  GetDiagnosticsId    () const override;
    std::string  GetDiagnosticsTitle () const override;
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

private:
    const Via6522  & m_via;
    Kind             m_kind = Kind::D;
};
