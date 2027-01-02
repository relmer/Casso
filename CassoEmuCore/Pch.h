#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <dbghelp.h>
#include <aclapi.h>

//
//  Host networking for the Uthernet II. With WIN32_LEAN_AND_MEAN, windows.h
//  does not include winsock.h, so winsock2.h can follow it here without the
//  two colliding.
//
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netfw.h>
#include <netlistmgr.h>
#include <sddl.h>
#include <userenv.h>

// <winnt.h> aliases these to the _bittest intrinsics, and CpuOperations::BitTest
// is the 6502 BIT instruction. CassoCore/Pch.h is where that actually bites --
// it compiles the definition, and its Byte typedef means every consumer of a
// CPU header goes through it anyway -- so this is belt and braces: a Pch that
// pulls Windows in should not leave the macro live behind it.
#undef BitTest
#undef BitTestAndSet
#undef BitTestAndReset
#undef BitTestAndComplement

#include <mmdeviceapi.h>

//  PlaySound, for CassoLink's cassette bootstrap. With WIN32_LEAN_AND_MEAN,
//  windows.h does not include mmsystem.h.
#include <mmsystem.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <propvarutil.h>
#include <shlobj.h>
#include <mapi.h>
#include <cfapi.h>
#include <shlwapi.h>
#include <cfapi.h>
#include <knownfolders.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <numeric>
#include <array>
#include <atomic>
#include <bitset>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <deque>
#include <execution>
#include <fcntl.h>
#include <filesystem>
#include <io.h>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <numbers>
#include <optional>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

//
//  The Windows surface the application needs, which arrived here with it.
//  These precede Ehm.h deliberately: Ehm picks its platform from whether
//  _WINDOWS_ is already defined, so including it first gets the wrong one.
//
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <dxgidebug.h>
#include <audioclient.h>
#include <commdlg.h>
#include <commctrl.h>
#include <richedit.h>
#include <winhttp.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <dwrite_3.h>
#include <shellscalingapi.h>
#include <d2d1_3.h>
#include <d2d1helper.h>
#include <dxgi1_2.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <crtdbg.h>
#include <shellapi.h>
#include <winioctl.h>
#include <shobjidl.h>
#include <xmllite.h>
#include <searchapi.h>
#include <filter.h>
#include <filterr.h>
#include <oledb.h>
#include <oledberr.h>
#include <commoncontrols.h>
#include <ole2.h>
#include <oleidl.h>
#include <wrl/event.h>
#include <wrl/implements.h>
#include <wrl/wrappers/corewrappers.h>
#include <roapi.h>
#include <eventtoken.h>
#include <windows.foundation.h>
#include <windows.graphics.printing.h>
#include <windows.storage.h>
#include <windows.applicationmodel.datatransfer.h>
#include <printmanagerinterop.h>
#include <documentsource.h>
#include <documenttarget.h>
#include <printpreview.h>
#include <DispatcherQueue.h>
#include <bcrypt.h>
#include <compressapi.h>

//
//  Self-update: Authenticode verification, package identity, and the
//  Windows Runtime package manager. WIN32_LEAN_AND_MEAN leaves wincrypt.h
//  out of windows.h, and wintrust.h needs it first.
//
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <appmodel.h>
#include <windows.management.deployment.h>

//
//  Game controllers. These come last in this block deliberately: dinput.h
//  drags in COM headers that leave propvarutil.h without the VARIANT macros
//  it needs (V_VT, V_UNION) if it is parsed first, which broke MeshCreator,
//  the one other project that includes this Pch.
//
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <Xinput.h>
#include <hidsdi.h>
#include <hidclass.h>
#include <dbt.h>

#include "../Ehm/Ehm.h"

//
//  Dxui's public umbrella header, and the only Dxui header a consumer includes.
//  It also supplies the ComPtr alias.
//
#include "../Dxui/Dxui.h"

using namespace std;
namespace fs = std::filesystem;

typedef unsigned char   Byte;
typedef signed   char   SByte;
typedef unsigned short  Word;

//  Last, since they use the headers above. The headers after the first are
//  included by hundreds of files, are slow to compile, and rarely change.
#include "PrecompiledTemplates.h"
#include "FetchBuffer.h"
#include "Debugger/RoutineProfile.h"
#include "Machines/Apple2/Common/WozMetadata.h"
