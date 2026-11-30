#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeProcessLauncher.h"
#include "CassoExplorer/ChooseMachineCommand.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeShellItem / FakeShellItemArray
//
//  The selection File Explorer passes to Invoke: items with a file system
//  path, or with none, as an item inside a ZIP folder has.
//
////////////////////////////////////////////////////////////////////////////////

class FakeShellItem : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IShellItem>
{
public:
    explicit FakeShellItem (std::wstring path) : m_path (std::move (path)) {}

    STDMETHODIMP BindToHandler  (IBindCtx *, REFGUID, REFIID, void **) override { return E_NOTIMPL; }
    STDMETHODIMP GetParent      (IShellItem **) override                     { return E_NOTIMPL; }
    STDMETHODIMP GetAttributes  (SFGAOF, SFGAOF *) override                  { return E_NOTIMPL; }
    STDMETHODIMP Compare        (IShellItem *, SICHINTF, int *) override     { return E_NOTIMPL; }

    STDMETHODIMP GetDisplayName (SIGDN form, LPWSTR * name) override
    {
        return (form == SIGDN_FILESYSPATH && !m_path.empty()) ? SHStrDupW (m_path.c_str(), name) : E_FAIL;
    }

private:
    std::wstring  m_path;
};


class FakeShellItemArray : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IShellItemArray>
{
public:
    explicit FakeShellItemArray (std::vector<std::wstring> paths)
    {
        for (const std::wstring & path : paths)
        {
            m_items.push_back (Microsoft::WRL::Make<FakeShellItem> (path));
        }
    }

    STDMETHODIMP BindToHandler              (IBindCtx *, REFGUID, REFIID, void **) override        { return E_NOTIMPL; }
    STDMETHODIMP GetPropertyStore           (GETPROPERTYSTOREFLAGS, REFIID, void **) override      { return E_NOTIMPL; }
    STDMETHODIMP GetPropertyDescriptionList (REFPROPERTYKEY, REFIID, void **) override             { return E_NOTIMPL; }
    STDMETHODIMP GetAttributes              (SIATTRIBFLAGS, SFGAOF, SFGAOF *) override             { return E_NOTIMPL; }
    STDMETHODIMP EnumItems                  (IEnumShellItems **) override                          { return E_NOTIMPL; }

    STDMETHODIMP GetCount (DWORD * count) override
    {
        *count = (DWORD) m_items.size();
        return S_OK;
    }

    STDMETHODIMP GetItemAt (DWORD index, IShellItem ** item) override
    {
        return index < m_items.size() ? m_items[index].CopyTo (item) : E_INVALIDARG;
    }

private:
    std::vector<ComPtr<FakeShellItem>>  m_items;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseMachineCommandTests
//
//  The package's "Open in Casso..." as File Explorer drives it: the
//  command's title and flags, and what choosing it starts.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ChooseMachineCommandTests)
{
public:

    static constexpr const wchar_t *  kCasso = L"C:\\Program Files\\Casso\\Casso.exe";


    static ComPtr<IExplorerCommand> MakeCommand (const std::shared_ptr<FakeProcessLauncher> & launcher)
    {
        ComPtr<IExplorerCommand>  command;

        AssertSucceeded (ChooseMachineCommand::Create (launcher, kCasso, IID_PPV_ARGS (&command)));
        return command;
    }


    static std::wstring GetTitle (IExplorerCommand & command)
    {
        LPWSTR        name = nullptr;
        std::wstring  title;

        AssertSucceeded (command.GetTitle (nullptr, &name));
        title = (name != nullptr) ? name : L"";
        CoTaskMemFree (name);

        return title;
    }



    TEST_METHOD (Command_IsLabeledOpenInCassoWithNoSubmenu)
    {
        auto                          launcher = std::make_shared<FakeProcessLauncher>();
        ComPtr<IExplorerCommand>      command  = MakeCommand (launcher);
        ComPtr<IEnumExplorerCommand>  rows;
        EXPCMDFLAGS                   flags    = ECF_HASSUBCOMMANDS;
        EXPCMDSTATE                   state    = 0;
        HRESULT                       hrRows   = S_OK;

        AssertSucceeded (command->GetFlags (&flags));
        AssertSucceeded (command->GetState (nullptr, FALSE, &state));

        Assert::AreEqual (std::wstring (L"Open in Casso..."), GetTitle (*command.Get()));
        Assert::IsTrue   ((flags & ECF_HASSUBCOMMANDS) == 0);
        Assert::IsTrue   (state == ECS_ENABLED);
        hrRows = command->EnumSubCommands (&rows);
        Assert::IsTrue   (FAILED (hrRows));
    }



    TEST_METHOD (Invoke_StartsThePickerForEachImage)
    {
        auto                      launcher = std::make_shared<FakeProcessLauncher>();
        ComPtr<IExplorerCommand>  command  = MakeCommand (launcher);
        ComPtr<IShellItemArray>   items    = Microsoft::WRL::Make<FakeShellItemArray> (std::vector<std::wstring> { L"C:\\disks\\game.dsk", L"", L"C:\\my disks\\hd.po" });

        launcher->present.push_back (kCasso);

        AssertSucceeded (command->Invoke (items.Get(), nullptr));

        Assert::AreEqual ((size_t) 2, launcher->launched.size(), L"the item without a path is passed over");
        Assert::AreEqual (std::wstring (kCasso), launcher->launched[0].exePath);
        Assert::AreEqual (std::wstring (L"--prompt-for-machine \"C:\\disks\\game.dsk\""),  launcher->launched[0].arguments);
        Assert::AreEqual (std::wstring (L"--prompt-for-machine \"C:\\my disks\\hd.po\""),  launcher->launched[1].arguments);
    }



    TEST_METHOD (WithoutCassoBesideTheDll_StartsNothing)
    {
        auto                      launcher = std::make_shared<FakeProcessLauncher>();
        ComPtr<IExplorerCommand>  command  = MakeCommand (launcher);
        ComPtr<IShellItemArray>   items    = Microsoft::WRL::Make<FakeShellItemArray> (std::vector<std::wstring> { L"C:\\disks\\game.dsk" });

        HRESULT                   hr       = command->Invoke (items.Get(), nullptr);

        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (launcher->launched.empty());
    }



    TEST_METHOD (Commands_AreFreedWhenReleased)
    {
        LONG  before = ChooseMachineCommand::GetObjectCount();

        {
            auto                      launcher = std::make_shared<FakeProcessLauncher>();
            ComPtr<IExplorerCommand>  command  = MakeCommand (launcher);
        }

        Assert::AreEqual (before, ChooseMachineCommand::GetObjectCount(), L"File Explorer can unload the DLL");
    }
};
