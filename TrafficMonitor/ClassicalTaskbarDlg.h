#pragma once
#include "TaskBarDlg.h"
class CClassicalTaskbarDlg :
    public CTaskBarDlg
{
private:
    void AdjustTaskbarWndPos(bool force_adjust) override;
    void InitTaskbarWnd() override;
    void ResetTaskbarPos() override;
    HWND GetParentHwnd() override;
    void CheckTaskbarOnTopOrBottom() override;
    CSize TaskbarSpace() const override;
    bool ReadTaskList(CRect& rect) const;
    CRect AvailableRect(const CRect& current) const;

    HWND m_hBar{}, m_hMin{};
    CRect m_original{ 0, 0, 0, 0 }, m_reserved{ 0, 0, 0, 0 };
    bool m_horizontal{};
};
