#pragma once

#include "Pch.h"

class MachinePickerModel;
class MachinePickerBody;





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerDialog
//
//  Lists the saved machines for an image. A machine that can't take the
//  image as it is has an amber warning icon and a line on what's missing.
//  The checkbox at the bottom opens a temporary copy of the selected
//  machine. Open is enabled when the model's CanOpen is true.
//
////////////////////////////////////////////////////////////////////////////////

class MachinePickerDialog : public DxuiDialogWindow
{
public:
    //  Returns whether the user clicked Open. The choice is in `model`.
    static bool  Run (HINSTANCE hInstance, const std::string & themeName, const std::wstring & imageName, MachinePickerModel & model);

    void  Configure (const IDxuiTheme * theme, MachinePickerModel & model, const std::wstring & imageName);

protected:
    void  OnCreate () override;

private:
    void  Refresh ();

    const IDxuiTheme    * m_theme = nullptr;   // non-owning
    MachinePickerModel  * m_model = nullptr;   // non-owning
    MachinePickerBody   * m_body  = nullptr;   // owned by the window
    DxuiButton          * m_open  = nullptr;   // owned by the button row
    std::wstring          m_imageName;
};
