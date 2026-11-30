#include "Pch.h"

#include "CassoExplorer/ChooseMachineCommand.h"
#include "CassoExplorer/Model/LaunchCommand.h"
#include "Config/FileAssociations.h"
#include "Seams/Win32ProcessLauncher.h"





std::atomic<LONG>  ChooseMachineCommand::s_objects = 0;





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::ClassFactory
//
//  The top command starts the Casso.exe in the DLL's folder.
//
////////////////////////////////////////////////////////////////////////////////

class ChooseMachineCommand::ClassFactory : public IClassFactory
{
public:
    ClassFactory()          { s_objects++; }
    virtual ~ClassFactory() { s_objects--; }

    STDMETHODIMP QueryInterface (REFIID riid, void ** ppv) override
    {
        HRESULT  hr = S_OK;



        CBREx (ppv != nullptr, E_POINTER);

        *ppv = nullptr;
        CBREx (riid == IID_IUnknown || riid == IID_IClassFactory, E_NOINTERFACE);

        *ppv = static_cast<IClassFactory *> (this);
        AddRef();

    Error:
        return hr;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return ++m_refCount;
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        ULONG  count = --m_refCount;



        if (count == 0)
        {
            delete this;
        }

        return count;
    }

    STDMETHODIMP CreateInstance (IUnknown * outer, REFIID riid, void ** ppv) override
    {
        HRESULT   hr               = S_OK;
        HMODULE   module           = nullptr;
        wchar_t   path[MAX_PATH]   = {};
        DWORD     length           = 0;
        BOOL      found            = FALSE;



        CBREx (outer == nullptr, CLASS_E_NOAGGREGATION);

        found = GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                    reinterpret_cast<LPCWSTR> (&ChooseMachineCommand::s_objects), &module);
        CWR (found);

        length = GetModuleFileNameW (module, path, ARRAYSIZE (path));
        CBREx (length > 0 && length < MAX_PATH, HRESULT_FROM_WIN32 (ERROR_INSUFFICIENT_BUFFER));

        hr = ChooseMachineCommand::Create (std::make_shared<Win32ProcessLauncher>(),
                                    LaunchCommand::GetSiblingPath (std::filesystem::path (path).parent_path().wstring(), LaunchCommand::kCassoExe),
                                    riid, ppv);
        CHR (hr);

    Error:
        return hr;
    }

    STDMETHODIMP LockServer (BOOL lock) override
    {
        if (lock)
        {
            s_objects++;
        }
        else
        {
            s_objects--;
        }

        return S_OK;
    }

private:
    std::atomic<ULONG>  m_refCount = 1;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::ChooseMachineCommand
//
////////////////////////////////////////////////////////////////////////////////

ChooseMachineCommand::ChooseMachineCommand (std::shared_ptr<IProcessLauncher> launcher, std::wstring cassoExe) :
    m_launcher (std::move (launcher)),
    m_cassoExe (std::move (cassoExe))
{
    s_objects++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::~ChooseMachineCommand
//
////////////////////////////////////////////////////////////////////////////////

ChooseMachineCommand::~ChooseMachineCommand()
{
    s_objects--;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::Create
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChooseMachineCommand::Create (std::shared_ptr<IProcessLauncher> launcher, const std::wstring & cassoExe, REFIID riid, void ** ppv)
{
    HRESULT                 hr      = S_OK;
    ChooseMachineCommand  * command = new (std::nothrow) ChooseMachineCommand (std::move (launcher), cassoExe);



    CBREx (command != nullptr, E_OUTOFMEMORY);

    hr = command->QueryInterface (riid, ppv);
    CHR (hr);

Error:
    if (command != nullptr)
    {
        command->Release();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::CreateClassFactory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChooseMachineCommand::CreateClassFactory (REFIID riid, void ** ppv)
{
    HRESULT          hr      = S_OK;
    ClassFactory   * factory = new (std::nothrow) ClassFactory();



    CBREx (factory != nullptr, E_OUTOFMEMORY);

    hr = factory->QueryInterface (riid, ppv);
    CHR (hr);

Error:
    if (factory != nullptr)
    {
        factory->Release();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::OpenImages
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChooseMachineCommand::OpenImages (const std::vector<std::wstring> & paths)
{
    HRESULT  hr     = S_OK;
    bool     exists = m_launcher->Exists (m_cassoExe);



    CBREx (exists, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    for (const std::wstring & path : paths)
    {
        hr = m_launcher->Launch (m_cassoExe, LaunchCommand::MakeCassoArguments (path, L"", LaunchCommand::CassoOpen::Choose));
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::QueryInterface
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::QueryInterface (REFIID riid, void ** ppv)
{
    HRESULT  hr = S_OK;



    CBREx (ppv != nullptr, E_POINTER);

    *ppv = nullptr;
    CBREx (riid == IID_IUnknown || riid == IID_IExplorerCommand, E_NOINTERFACE);

    *ppv = static_cast<IExplorerCommand *> (this);
    AddRef();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::AddRef
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP_(ULONG) ChooseMachineCommand::AddRef()
{
    return ++m_refCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::Release
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP_(ULONG) ChooseMachineCommand::Release()
{
    ULONG  count = --m_refCount;



    if (count == 0)
    {
        delete this;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::GetTitle (IShellItemArray *, LPWSTR * name)
{
    return SHStrDupW (FileAssociations::kChooseLabel, name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::GetIcon
//
//  Casso's icon.
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::GetIcon (IShellItemArray *, LPWSTR * icon)
{
    HRESULT  hr = S_OK;



    CBREx (icon != nullptr, E_POINTER);

    *icon = nullptr;

    hr = SHStrDupW ((m_cassoExe + L",0").c_str(), icon);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::GetToolTip
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::GetToolTip (IShellItemArray *, LPWSTR * tip)
{
    if (tip != nullptr)
    {
        *tip = nullptr;
    }

    return E_NOTIMPL;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::GetCanonicalName
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::GetCanonicalName (GUID * guid)
{
    if (guid == nullptr)
    {
        return E_POINTER;
    }

    *guid = GUID_NULL;
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::GetState
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::GetState (IShellItemArray *, BOOL, EXPCMDSTATE * state)
{
    if (state == nullptr)
    {
        return E_POINTER;
    }

    *state = ECS_ENABLED;
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::Invoke
//
//  The file system path of each selected image. An item with no path, such
//  as one inside a ZIP folder, is passed over.
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::Invoke (IShellItemArray * items, IBindCtx *)
{
    HRESULT                    hr    = S_OK;
    DWORD                      count = 0;
    std::vector<std::wstring>  paths;



    CBREx (items != nullptr, E_INVALIDARG);

    hr = items->GetCount (&count);
    CHR (hr);

    for (DWORD i = 0; i < count; i++)
    {
        Microsoft::WRL::ComPtr<IShellItem>  item;
        LPWSTR                              path   = nullptr;
        HRESULT                             hrItem = items->GetItemAt (i, &item);

        if (SUCCEEDED (hrItem))
        {
            hrItem = item->GetDisplayName (SIGDN_FILESYSPATH, &path);
        }

        if (SUCCEEDED (hrItem))
        {
            paths.emplace_back (path);
            CoTaskMemFree (path);
        }
    }

    hr = OpenImages (paths);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::GetFlags
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::GetFlags (EXPCMDFLAGS * flags)
{
    if (flags == nullptr)
    {
        return E_POINTER;
    }

    *flags = ECF_DEFAULT;
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommand::EnumSubCommands
//
//  The command has no submenu.
//
////////////////////////////////////////////////////////////////////////////////

STDMETHODIMP ChooseMachineCommand::EnumSubCommands (IEnumExplorerCommand ** commands)
{
    if (commands != nullptr)
    {
        *commands = nullptr;
    }

    return E_NOTIMPL;
}
