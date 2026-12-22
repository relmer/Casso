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

    //  The cassowary of Casso's application icon, traced as an outline, for Add
    //  to Casso. Remove from Casso adds File Explorer's accent slash over it,
    //  as File Explorer's own Unpin does over its pin.
    static constexpr const char *     kCassowarySvg =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" fill=\"none\" viewBox=\"0 0 16 16\">"
        "<path fill=\"{BODY}\" stroke=\"{INK}\" stroke-linejoin=\"round\" d=\""
        "M5.65 0.9Q6.3 0.78 6.48 0.78Q6.67 0.78 7.04 1Q7.41 1.21 7.78 1.59Q8.15 1.96 8.43 2.36Q8.71 2.76 9.02 3.45"
        "Q9.33 4.13 9.58 4.93Q9.83 5.74 10.17 7.6Q10.51 9.46 11.22 10.11Q11.93 10.76 12.28 11.38Q12.62 12 12.55 12.15"
        "Q12.49 12.31 11.81 11.97Q11.13 11.62 10.54 11.47Q9.95 11.32 9.39 11.32Q8.84 11.32 8.31 11.56Q7.78 11.81 7.54 11.84"
        "Q7.29 11.87 7.16 11.97Q7.04 12.06 6.98 12.52Q6.92 12.99 7.19 13.45Q7.47 13.92 7.47 14.23Q7.47 14.54 7.54 14.63"
        "Q7.6 14.72 7.72 15Q7.85 15.28 5.8 15.28Q3.76 15.28 3.6 14.41Q3.45 13.55 3.57 11.9Q3.69 10.26 3.82 9.7"
        "Q3.94 9.15 4.25 8.5Q4.56 7.85 4.9 7.47Q5.24 7.1 5.37 6.67Q5.49 6.23 5.4 5.21Q5.3 4.19 4.72 3.01"
        "Q4.13 1.83 4.56 1.43Q4.99 1.03 5.65 0.9Z\"/>"
        "</svg>";
    static constexpr const char *     kRemoveSlashSvg =
        "<path fill=\"{ACC}\" d=\"M.146.146a.5.5 0 0 1 .708 0l15 15a.5.5 0 0 1-.708.708l-15-15a.5.5 0 0 1 0-.708Z\"/>"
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
