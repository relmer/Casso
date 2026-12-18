#pragma once

#include "Pch.h"
#include "MemoryDevice.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Forward declarations
//
////////////////////////////////////////////////////////////////////////////////

class MemoryBus;

struct DeviceConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  FactoryFunc
//
////////////////////////////////////////////////////////////////////////////////

using FactoryFunc = function<unique_ptr<MemoryDevice> (const DeviceConfig &, MemoryBus &)>;





////////////////////////////////////////////////////////////////////////////////
//
//  ComponentRegistry
//
////////////////////////////////////////////////////////////////////////////////

class ComponentRegistry
{
public:
    void Register (const string & typeName, FactoryFunc factory);

    unique_ptr<MemoryDevice> Create (
        const string & typeName,
        const DeviceConfig & config,
        MemoryBus & bus) const;

    bool IsRegistered (const string & typeName) const;

    vector<string> GetRegisteredTypes () const;

    static void RegisterBuiltinDevices (ComponentRegistry & registry);

private:
    // Per registry, so machines built on different threads, as the boot
    // check builds them, never write the same map.
    unordered_map<string, FactoryFunc>  m_factories;
};

