#pragma once

#include "Pch.h"

#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "Seams/Win32ContextMenuLayout.h"
#include "Seams/Win32ExplorerCommandEntries.h"
#include "Seams/Win32PackagedCommands.h"
#include "Seams/Win32RegistryReader.h"
#include "Seams/Win32ShellMenuHandlers.h"
#include "Seams/Win32WindowsCommands.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerMenus
//
//  The window's menus: the list's, the tree's and the header's, Open
//  with, New, the pins, packaged and Windows commands, and each verb's
//  label, glyph and File Explorer icon.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerMenus
{
public:
    explicit ExplorerMenus (ExplorerContext & context);

    static constexpr const wchar_t *  kExplorerIconFolder    = L"\\SystemApps\\MicrosoftWindows.Client.FileExp_cw5n1h2txyewy\\FileExplorerExtensions\\Assets\\images\\contrast-standard\\";

    //  A 5.25-inch floppy in File Explorer's icon hand: a 16-unit jacket with
    //  the write-protect notch cut in its edge, its hub ring and index hole,
    //  and the head slot in the accent. {INK}, {ACC}
    //  and {BODY} take the theme's outline, accent and fill.
    static constexpr const char *     kFloppy525Svg =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" fill=\"none\" viewBox=\"0 0 16 16\">"
        "<path fill=\"{BODY}\" stroke=\"{INK}\" d=\"M13.5 1.5h-11a1 1 0 0 0-1 1v11a1 1 0 0 0 1 1h11a1 1 0 0 0 1-1V5.5h-1V3.5h1v-1a1 1 0 0 0-1-1Z\"/>"
        "<circle cx=\"8\" cy=\"6.5\" r=\"2.25\" stroke=\"{INK}\"/>"
        "<circle cx=\"4.5\" cy=\"6.5\" r=\".6\" fill=\"{INK}\"/>"
        "<rect x=\"7.25\" y=\"10\" width=\"1.5\" height=\"4\" rx=\".75\" fill=\"{ACC}\"/>"
        "</svg>";

    //  Info, for About: a ring with the i in the accent.
    static constexpr const char *     kAboutSvg =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" fill=\"none\" viewBox=\"0 0 16 16\">"
        "<circle cx=\"8\" cy=\"8\" r=\"7\" fill=\"{BODY}\" stroke=\"{INK}\"/>"
        "<rect x=\"7.25\" y=\"6.5\" width=\"1.5\" height=\"5.5\" rx=\".75\" fill=\"{ACC}\"/>"
        "<circle cx=\"8\" cy=\"4.5\" r=\".9\" fill=\"{ACC}\"/>"
        "</svg>";

    //  A padlock, shut for Lock, its shackle swung open for Unlock, with the
    //  keyhole in the accent.
    static constexpr const char *     kLockSvg =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" fill=\"none\" viewBox=\"0 0 16 16\">"
        "<path stroke=\"{INK}\" d=\"M5 7.5v-3a3 3 0 0 1 6 0v3\"/>"
        "<rect x=\"2.5\" y=\"7.5\" width=\"11\" height=\"7\" rx=\"1.5\" fill=\"{BODY}\" stroke=\"{INK}\"/>"
        "<rect x=\"7.25\" y=\"9.5\" width=\"1.5\" height=\"3\" rx=\".75\" fill=\"{ACC}\"/>"
        "</svg>";
    static constexpr const char *     kUnlockSvg =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" fill=\"none\" viewBox=\"0 0 16 16\">"
        "<path stroke=\"{INK}\" d=\"M5 7.5v-3a3 3 0 0 1 5.8-1.1\"/>"
        "<rect x=\"2.5\" y=\"7.5\" width=\"11\" height=\"7\" rx=\"1.5\" fill=\"{BODY}\" stroke=\"{INK}\"/>"
        "<rect x=\"7.25\" y=\"9.5\" width=\"1.5\" height=\"3\" rx=\".75\" fill=\"{ACC}\"/>"
        "</svg>";

    //  Full Send status: the Apple key's apple in outline, and an arrow in the
    //  accent from its middle out through the bite.
    static constexpr const char *     kFullSendSvg =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" fill=\"none\" viewBox=\"0 0 16 16\">"
        "<g transform=\"translate(0.2 2.4) scale(0.5)\" stroke=\"{INK}\" stroke-width=\"2\" stroke-linejoin=\"round\">"
        "<path d=\"M15.769,0c0.053,0,0.106,0,0.162,0c0.13,1.606-0.483,2.806-1.228,3.675c-0.731,0.863-1.732,1.7-3.351,1.573c-0.108-1.583,0.506-2.694,1.25-3.561C13.292,0.879,14.557,0.16,15.769,0z\"/>"
        "<path fill=\"{BODY}\" d=\"M20.67,16.716c0,0.016,0,0.03,0,0.045c-0.455,1.378-1.104,2.559-1.896,3.655c-0.723,0.995-1.609,2.334-3.191,2.334c-1.367,0-2.275-0.879-3.676-0.903c-1.482-0.024-2.297,0.735-3.652,0.926c-0.155,0-0.31,0-0.462,0c-0.995-0.144-1.798-0.932-2.383-1.642"
        "c-1.725-2.098-3.058-4.808-3.306-8.276c0-0.34,0-0.679,0-1.019c0.105-2.482,1.311-4.5,2.914-5.478c0.846-0.52,2.009-0.963,3.304-0.765c0.555,0.086,1.122,0.276,1.619,0.464c0.471,0.181,1.06,0.502,1.618,0.485c0.378-0.011,0.754-0.208,1.135-0.347"
        "c1.116-0.403,2.21-0.865,3.652-0.648c1.733,0.262,2.963,1.032,3.723,2.22c-1.466,0.933-2.625,2.339-2.427,4.74C17.818,14.688,19.086,15.964,20.67,16.716z\"/>"
        "</g>"
        "<path stroke=\"{ACC}\" stroke-linecap=\"round\" stroke-linejoin=\"round\" d=\"M6 9h9m-2-2 2 2-2 2\"/>"
        "</svg>";

    //  File Explorer's three icon colors in each theme: its outline, its accent
    //  and the light theme's fill inside an outline.
    static constexpr const char *     kDarkInk     = "#E0DFDF";
    static constexpr const char *     kDarkAccent  = "#4CC2FF";
    static constexpr const char *     kLightInk    = "#555";
    static constexpr const char *     kLightAccent = "#0078D4";
    static constexpr const char *     kLightBody   = "#FAFAFA";

    //  Casso's art with its {INK}, {ACC} and {BODY} set for the theme.
    static std::string  ApplyIconPalette   (std::string svg, bool dark);

    //  A dark theme icon of File Explorer's in its light theme's colors, for one
    //  the light theme has no file for.
    static std::string  ConvertDarkToLight (std::string svg);
    static constexpr int       kMenuIconDip        = 16;     // DxuiPopupMenu's row icon

    //  The commands of the menu open now, alive for as long as it is open.
    std::vector<std::shared_ptr<DxuiCommand>> &  GetMenuCommands () { return m_menuCommands; }

    //  The commands installed apps add to Explorer's menus, and New's choices.
    void  StartPackagedCommands   (HWND hwnd, UINT message, UINT assocMessage);
    void  RefreshPackagedCommands ()                                          { m_packagedCommands.Refresh(); }

    void  AddPinMenuCommand     (std::vector<DxuiPopupMenuItem> & items, const std::wstring & folder);
    void  AddOpenRows           (std::vector<DxuiPopupMenuItem> & items, const Location & location, bool withOpen);
    void  AddNewChoices     (std::vector<DxuiPopupMenuItem> & items, const Location & target,
                             std::shared_ptr<const DxuiCommand> folder, std::shared_ptr<const DxuiCommand> disk);
    void  RunNewChoice      (const Location & target, const std::wstring & verb);

    //  The rows of the Sort, Group by and View menus, shared by the command
    //  bar and the list's background menu.
    std::vector<DxuiPopupMenuItem>  GetSortChoices         ();
    std::vector<DxuiPopupMenuItem>  GetGroupChoices        ();
    std::vector<DxuiPopupMenuItem>  GetViewChoices         ();
    void                            AddViewMenus           (std::vector<DxuiPopupMenuItem> & items);
    bool                            ShowScrollbarMenu      (const DxuiMouseEvent & ev);
    void                            AddPackagedCommands    (std::vector<DxuiPopupMenuItem> & items);
    HRESULT                         RunAskCopilot          (const std::wstring & path);
    void                            AddPackagedCommandsFor (std::vector<DxuiPopupMenuItem> & items, const std::vector<std::wstring> & paths, Win32ExplorerCommandEntries::ItemKind kind);
    void                            AddMenuEnd             (std::vector<DxuiPopupMenuItem> & items, std::function<void()> showMore);
    std::vector<DxuiPopupMenuItem>  GetPrimaryItems        (std::vector<std::shared_ptr<const DxuiCommand>> commands) const;
    void                            AddIconCommand         (std::vector<std::shared_ptr<const DxuiCommand>> & iconCommands, CassoExplorerActions::Verb verb);
    void                            InsertPrimaryItems     (std::vector<DxuiPopupMenuItem> & items, std::vector<std::shared_ptr<const DxuiCommand>> iconCommands) const;
    Win32ContextMenuLayout          ReadLayout             () const;
    void                            AddFileActions         (std::vector<DxuiPopupMenuItem> & items, const std::vector<std::wstring> & paths);
    void                            AddSendToMenu          (std::vector<DxuiPopupMenuItem> & items, const std::vector<std::wstring> & paths);
    void                            AddPackagedEntry       (std::vector<DxuiPopupMenuItem> & items, const Win32ExplorerCommandEntries::Entry & entry, const std::vector<std::wstring> & paths);
    bool                            AddWindowsCommands     (std::vector<DxuiPopupMenuItem> & items, const std::vector<std::wstring> & paths, Win32ExplorerCommandEntries::ItemKind kind);
    void                            SetCommandItemIds      (std::vector<std::wstring> ids) { m_packagedCommands.SetItemIds (ids); m_windowsCommands.SetItemIds (std::move (ids)); }
    void                            AddShellMenuCommands   (std::vector<DxuiPopupMenuItem> & items, const std::vector<std::wstring> & paths);
    static const wchar_t *          GetShellVerbSvgName    (const std::string & verb);
    bool                            GetSelectionKind       (std::vector<std::wstring> & outPaths, Win32ExplorerCommandEntries::ItemKind & outKind) const;
    void                            ShowListHeaderMenu     (int x, int y, int column);
    void                            ShowListContextMenu    (int x, int y, int group = -1);
    void  AddMenuCommand         (std::vector<DxuiPopupMenuItem> & items, const wchar_t * label, std::function<void()> dispatch, const wchar_t * accelerator = L"", const wchar_t * menuGlyph = nullptr);
    void                                    AddOpenWithMenu        (std::vector<DxuiPopupMenuItem> & items);
    void                                    AddChooseMachine       (std::vector<DxuiPopupMenuItem> & items, std::function<std::wstring()> imagePath);
    static const wchar_t                  * GetVerbGlyph           (CassoExplorerActions::Verb verb);
    static int                              GetIconOrder           (CassoExplorerActions::Verb verb);
    void                                    ShowViewOnButton       ();
    bool                                    IsListVerbOffered      (CassoExplorerActions::Verb verb) const;
    void                                    AddCopyAsMenu          (std::vector<DxuiPopupMenuItem> & items);
    void                                    SetCommandBarDropDowns ();
    static const wchar_t                  * GetVerbLabel           (CassoExplorerActions::Verb verb);
    static const wchar_t                  * GetVerbMenuGlyph       (CassoExplorerActions::Verb verb);
    static const wchar_t                  * GetVerbMenuSvgName     (CassoExplorerActions::Verb verb);
    static std::wstring                     GetIconButtonTip       (const DxuiCommand & command);
    void                                    ApplyMenuSvgs          ();
    const std::string                     * GetMenuSvg             (const wchar_t * name);
    std::shared_ptr<const DxuiIconImage>    GetOpenMenuImage       (bool browsable, const std::wstring & path);
    std::shared_ptr<const DxuiIconImage>    GetVerbMenuImage       (CassoExplorerActions::Verb verb);
    std::shared_ptr<const DxuiIconImage>    GetStockMenuImage      (SHSTOCKICONID id);
    std::shared_ptr<const DxuiIconImage>    GetIconFileMenuImage   (const std::wstring & file, int index);
    std::shared_ptr<const DxuiIconImage>    GetFileMenuImage       (const std::wstring & path);

private:
    std::vector<DxuiPopupMenuItem>  TakePropertiesItems    (std::vector<DxuiPopupMenuItem> & items);

    ExplorerContext  & m_context;
    std::vector<std::shared_ptr<DxuiCommand>>  m_menuCommands;
    Win32PackagedCommands                      m_packagedCommands;
    Win32ShellMenuHandlers                     m_shellMenuHandlers;
    Win32RegistryReader                        m_registryReader;
    Win32WindowsCommands                       m_windowsCommands { m_registryReader };
    bool                                       m_commandsStarted = false;    // the Context menu page is read from the registry once started
    std::map<std::wstring, std::unique_ptr<std::string>>  m_menuSvgs;
    std::map<std::wstring, std::shared_ptr<const DxuiIconImage>>  m_openMenuImages;
};
