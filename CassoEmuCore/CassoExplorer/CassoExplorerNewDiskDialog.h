#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DiskOperations.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices
//
//  The choices the new-disk and format dialogs offer, the runner request a
//  set of them becomes, and the rules each field's value must meet. Kept apart
//  from the dialog so the mapping and the rules are testable without a window.
//
////////////////////////////////////////////////////////////////////////////////

class CassoExplorerNewDiskChoices
{
public:
    struct Choice
    {
        const wchar_t  * label;
        const char     * value;
    };

    static constexpr Choice  kFormats[] =
    {
        { L"DOS 3.3",      "dos33"  },
        { L"ProDOS",       "prodos" },
        { L"Apple Pascal", "pascal" },
        { L"CP/M",         "cpm"    },
        { L"Unformatted",  "none"   },
        { L"DOS 3.2",      "dos32"  },
        { L"HFS",          "hfs"    },
        { L"SOS (Apple ///)", "sos" },
        { L"ProDOS and SOS",  "prodos+sos" },
    };

    static constexpr Choice  kContainers[] =
    {
        { L"WOZ (.woz)",            "woz"  },
        { L"DOS order (.dsk)",      "dsk"  },
        { L"ProDOS order (.po)",    "po"   },
        { L"Nibble (.nib)",         "nib"  },
        { L"Nibble (.nb2)",         "nb2"  },
        { L"Hard disk (.hdv)",      "hdv"  },
        { L"2IMG (.2mg)",           "2mg"  },
        { L"Disk Copy 4.2 (.dc42)", "dc42" },
        { L"13-sector (.d13)",      "d13"  },
        { L"Trackstar (.app)",      "app"  },
    };

    //  The sizes a ProDOS volume can be made at, then the larger HFS sizes and
    //  an HFS size typed in.
    static constexpr Choice  kSizes[] =
    {
        { L"140K (5.25\" disk)",       "140k"  },
        { L"400K (3.5\" disk)",        "400k"  },
        { L"720K (3.5\" disk)",        "720k"  },
        { L"800K (3.5\" disk)",        "800k"  },
        { L"1.44 MB (3.5\" HD disk)",  "1440k" },
        { L"5 MB hard disk",           "5m"    },
        { L"10 MB hard disk",          "10m"   },
        { L"20 MB hard disk",          "20m"   },
        { L"32 MB hard disk",          "32m"   },
        { L"100 MB hard disk (HFS)",   "100m"  },
        { L"500 MB hard disk (HFS)",   "500m"  },
        { L"1 GB hard disk (HFS)",     "1g"    },
        { L"2 GB hard disk (HFS)",     "2g"    },
        { L"Custom size (HFS)",        ""      },
    };

    static constexpr int  kSize140K   = 0;   // indices into kSizes
    static constexpr int  kSize400K   = 1;
    static constexpr int  kSize720K   = 2;
    static constexpr int  kSize800K   = 3;
    static constexpr int  kSize1440K  = 4;
    static constexpr int  kSize5M     = 5;
    static constexpr int  kSize10M    = 6;
    static constexpr int  kSize32M    = 8;
    static constexpr int  kSize1G     = 11;
    static constexpr int  kSizeCustom = (int) ARRAYSIZE (kSizes) - 1;

    //  CP/M's two boot disks, the default first.
    static constexpr const wchar_t *  kCpmSystems[] =
    {
        L"CP/AM 5.1 (Applied Engineering Z-RAM)",
        L"CP/M 2.23 (Microsoft SoftCard)",
    };

    static std::vector<std::wstring>  GetFormatLabels    ();
    static std::vector<std::wstring>  GetContainerLabels ();
    static std::vector<std::wstring>  GetCpmSystemLabels ();
    static std::vector<std::wstring>  GetSizeLabels      ();

    //  What `--bootable` receives: the image's path when one is typed, the word
    //  for a SoftCard when that's the CP/M system chosen, and otherwise nothing,
    //  which takes the stock disk.
    static std::string   MakeBootSource (int formatIndex, int cpmSystemIndex, const std::wstring & image);

    //  The request for the chosen indices. An index out of range takes the
    //  first choice; with an empty volume, the runner's default applies. The custom
    //  size choice takes `customSize`, such as 1500M.
    static DiskOperations::NewDiskRequest  MakeRequest (int formatIndex, int containerIndex, const std::wstring & volume, bool bootable, int sizeIndex = 0,
                                                        const std::wstring & customSize = {});

    //  The file name with the container's extension, added unless the name
    //  ends in a disk image's extension. "Drive 3.5" becomes "Drive 3.5.po".
    static std::wstring  ApplyExtension (const std::wstring & name, int containerIndex);

    //  The container, and the format where the extension implies one, that a
    //  typed extension asks for: .po a ProDOS-order ProDOS disk, .dsk and .do
    //  a DOS-order DOS 3.3 disk, .nib a nibble DOS 3.3 disk, .d13 a 13-sector
    //  DOS 3.2 disk, .woz a WOZ image of either. False, both left alone, for any other extension or none;
    //  `outFormat` is -1 where the extension implies no format.
    static bool          GetChoicesForExtension (const std::wstring & name, int & outContainer, int & outFormat);

    //  Why a field's value cannot be used, or empty when it can. The file name
    //  is also refused when `exists` reports the name, extension added, as
    //  taken.
    static std::wstring  ValidateFileName  (const std::wstring & name, int containerIndex, const std::function<bool (const std::wstring &)> & exists);
    static std::wstring  ValidateVolume    (int formatIndex, const std::wstring & volume);
    static std::wstring  ValidateSize      (int formatIndex, int containerIndex, int sizeIndex, const std::wstring & customSize = {});

    //  The most characters the volume field takes for a format: a DOS 3.3
    //  volume number's three digits, or a ProDOS name's fifteen characters.
    static size_t        GetVolumeMaxLength (int formatIndex);

    //  ProDOS, SOS, and ProDOS and SOS: one file system, which differ only in
    //  the computers a bootable disk starts.
    static bool          IsProDosFamily     (int formatIndex);

    static constexpr int     kFormatDos33           = 0;   // indices into kFormats
    static constexpr int     kFormatProDos          = 1;
    static constexpr int     kFormatPascal          = 2;
    static constexpr int     kFormatCpm             = 3;
    static constexpr int     kFormatNone            = 4;
    static constexpr int     kFormatDos32           = 5;
    static constexpr int     kFormatHfs             = 6;
    static constexpr int     kFormatSos             = 7;
    static constexpr int     kFormatProDosSos       = 8;
    static constexpr size_t  kMaxFileNameLength     = 200;
    static constexpr size_t  kMaxDos33VolumeLength  = 3;
    static constexpr size_t  kMaxProDosVolumeLength = 15;
    static constexpr size_t  kMaxPascalVolumeLength = 7;
    static constexpr size_t  kMaxHfsVolumeLength    = 27;
    static constexpr size_t  kMaxCustomSizeLength   = 11;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskPanel
//
//  The form's rows, laid out one under another, each a label beside its field.
//  A field's error takes the room its message needs under that field and
//  pushes the rows below it down. The name and container rows are hidden when
//  formatting an image that already exists.
//
////////////////////////////////////////////////////////////////////////////////

class CassoExplorerNewDiskPanel : public DxuiPanel
{
public:
    struct Children
    {
        DxuiLabel       * nameLabel      = nullptr;
        DxuiTextInput   * name           = nullptr;
        DxuiFieldError  * nameError      = nullptr;
        DxuiLabel       * containerLabel = nullptr;
        DxuiComboBox    * container      = nullptr;
        DxuiLabel       * formatLabel    = nullptr;
        DxuiComboBox    * format         = nullptr;
        DxuiLabel       * sizeLabel      = nullptr;
        DxuiComboBox    * size           = nullptr;
        DxuiLabel       * customLabel    = nullptr;
        DxuiTextInput   * custom         = nullptr;
        DxuiFieldError  * sizeError      = nullptr;
        DxuiLabel       * volumeLabel    = nullptr;
        DxuiTextInput   * volume         = nullptr;
        DxuiFieldError  * volumeError    = nullptr;
        DxuiCheckbox    * bootable       = nullptr;
        DxuiLabel       * systemLabel    = nullptr;
        DxuiComboBox    * system         = nullptr;
        DxuiLabel       * imageLabel     = nullptr;
        DxuiTextInput   * image          = nullptr;

        //  Format mode's first row: the image being formatted, not editable.
        DxuiLabel       * fileLabel      = nullptr;
        DxuiLabel       * fileName       = nullptr;
    };

    using TipFn = std::function<std::wstring (IDxuiControl * field)>;

    void  Init              (const Children & children, bool showNameRows);
    void  SetOnChildPressed (std::function<void (IDxuiControl *)> fn) { m_onPressed = std::move (fn); }

    //  The tip service for a hovered field's tip, and the text for each field;
    //  a field with no text has no tip.
    void  SetTips (DxuiTipService * tips, TipFn tipFor) { m_tips = tips; m_tipFor = std::move (tipFor); }

    //  What the panel measures its errors with. Without both, an error is taken
    //  to need a single line.
    void  SetMeasure (IDxuiTextRenderer * text, const IDxuiTheme * theme) { m_text = text; m_theme = theme; }

    //  The height the rows need at the panel's width, errors included.
    int   GetRequiredHeightPx () const { return ArrangeRows (m_boundsDip, m_scaler, false); }

    void  Layout  (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

    static constexpr int  kLabelWidthDip     = 110;

private:
    //  Places the rows down from the top of `bounds`, or only measures them,
    //  and returns how tall they come to.
    int   ArrangeRows      (const RECT & bounds, const DxuiDpiScaler & scaler, bool place) const;
    int   GetErrorHeightPx (const DxuiFieldError & error, int widthPx, const DxuiDpiScaler & scaler) const;
    void  UpdateTooltip    (int x, int y);

    Children                               m_kids;
    bool                                   m_showNameRows = true;
    std::function<void (IDxuiControl *)>   m_onPressed;
    DxuiTipService                       * m_tips         = nullptr;
    TipFn                                  m_tipFor;
    IDxuiTextRenderer                    * m_text         = nullptr;
    const IDxuiTheme                     * m_theme        = nullptr;
    DxuiDpiScaler                          m_scaler;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskDialog
//
//  Collects what a new disk image or a format needs, checking each field as it
//  changes and confirming only when every field passes. In format mode there
//  is no file to name: the image's own name shows, not editable, above the
//  format, volume and bootable rows.
//
////////////////////////////////////////////////////////////////////////////////

class CassoExplorerNewDiskDialog : public DxuiDialogWindow
{
public:
    struct Outcome
    {
        bool                            confirmed = false;
        std::wstring                    fileName;
        DiskOperations::NewDiskRequest  request;
    };

    //  Whether a file name is taken in the folder the image will go in, asked
    //  as the name is typed. None skips the check.
    using ExistsFn = std::function<bool (const std::wstring & fileName)>;

    //  Runs the dialog modally over `owner`, the format list starting at
    //  `formatIndex`. With `appleDrive`, the target is a linked Apple's drive
    //  rather than an image file. The container and size lists start at
    //  containerIndex and sizeIndex.
    static Outcome  Ask (HWND owner, const IDxuiTheme * theme, bool formatMode, const ExistsFn & exists = {},
                         int formatIndex = CassoExplorerNewDiskChoices::kFormatDos33, const std::wstring & target = {}, bool appleDrive = false,
                         int containerIndex = 0, int sizeIndex = 0);

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;

private:
    //  Checks every field, shows each one's error under it, and fits the window
    //  to the rows the errors leave.
    void  Revalidate   ();

    //  Sets the container and format to what the name's extension asks for,
    //  when the extension typed has just changed to one that asks.
    void  FollowTypedExtension (const std::wstring & name);

    //  Grows or shrinks the window by the difference between the room the rows
    //  have and the room they need.
    void  FitToContent     ();
    void  FitBeforeShowing ();

    const IDxuiTheme    * m_theme          = nullptr;
    bool                  m_formatMode     = false;
    bool                  m_appleDrive     = false;
    int                   m_formatIndex    = CassoExplorerNewDiskChoices::kFormatDos33;
    int                   m_containerIndex = 0;
    int                   m_sizeIndex      = 0;
    std::wstring          m_target;
    bool                  m_fitted         = false;
    ExistsFn              m_exists;
    std::wstring          m_typedExtension;
    DxuiButton          * m_ok             = nullptr;
    DxuiFieldValidator    m_validator;
    DxuiTooltip           m_tooltip;
    DxuiTipService        m_tips           { m_tooltip };
    Outcome               m_outcome;
    DxuiLabel             m_nameLabel;
    DxuiTextInput         m_name;
    DxuiFieldError        m_nameError;
    DxuiLabel             m_containerLabel;
    DxuiComboBox          m_container;
    DxuiLabel             m_formatLabel;
    DxuiComboBox          m_format;
    DxuiLabel             m_sizeLabel;
    DxuiComboBox          m_size;
    DxuiLabel             m_customLabel;
    DxuiTextInput         m_custom;
    DxuiFieldError        m_sizeError;
    DxuiLabel             m_volumeLabel;
    DxuiLabel             m_fileLabel;
    DxuiLabel             m_fileName;
    DxuiTextInput         m_volume;
    DxuiFieldError        m_volumeError;
    DxuiCheckbox             m_bootable { L"Bootable (copies the stock system files)" };
    DxuiLabel                    m_systemLabel;
    DxuiComboBox                 m_system;
    DxuiLabel                    m_imageLabel;
    DxuiTextInput                m_image;
    CassoExplorerNewDiskPanel  * m_body        = nullptr;
};
