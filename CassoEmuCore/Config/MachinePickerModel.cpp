#include "Pch.h"

#include "Config/MachinePickerModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModel::SetRows
//
//  Selects the last selected machine, else the first that takes the image
//  as it is, else the first row.
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerModel::SetRows (std::vector<Row> rows, std::string_view lastSelectedId)
{
    int  firstAsIs = -1;



    m_rows        = std::move (rows);
    m_selected    = m_rows.empty() ? -1 : 0;
    m_isTemporary = false;

    for (int i = (int) m_rows.size() - 1; i >= 0; i--)
    {
        firstAsIs = m_rows[(size_t) i].check.fit == MachineFit::AsIs ? i : firstAsIs;
    }

    m_selected = firstAsIs >= 0 ? firstAsIs : m_selected;

    for (int i = 0; i < (int) m_rows.size(); i++)
    {
        if (_stricmp (m_rows[(size_t) i].machine->id, std::string (lastSelectedId).c_str()) == 0)
        {
            m_selected = i;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModel::Select
//
////////////////////////////////////////////////////////////////////////////////

void MachinePickerModel::Select (int index)
{
    if (index >= 0 && index < (int) m_rows.size())
    {
        m_selected = index;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModel::CanOpen
//
////////////////////////////////////////////////////////////////////////////////

bool MachinePickerModel::CanOpen() const
{
    const Row  * row = GetSelectedRow();



    if (row == nullptr)
    {
        return false;
    }

    return row->check.fit == MachineFit::AsIs || (row->check.fit == MachineFit::NeedsAdditions && m_isTemporary);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModel::CanCopy
//
//  Whether the checkbox is enabled.
//
////////////////////////////////////////////////////////////////////////////////

bool MachinePickerModel::CanCopy() const
{
    const Row  * row = GetSelectedRow();



    return row != nullptr && row->check.fit != MachineFit::CantBoot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModel::GetCopyLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MachinePickerModel::GetCopyLabel() const
{
    const Row  * row = GetSelectedRow();



    if (row == nullptr)
    {
        return {};
    }

    return LaunchPlacement::FormatTemporaryLabel (row->check, *row->machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModel::GetSelectedId
//
////////////////////////////////////////////////////////////////////////////////

std::string MachinePickerModel::GetSelectedId() const
{
    const Row  * row = GetSelectedRow();



    return row != nullptr ? std::string (row->machine->id) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModel::GetSelectedRow
//
////////////////////////////////////////////////////////////////////////////////

const MachinePickerModel::Row * MachinePickerModel::GetSelectedRow() const
{
    if (m_selected < 0 || m_selected >= (int) m_rows.size())
    {
        return nullptr;
    }

    return &m_rows[(size_t) m_selected];
}
