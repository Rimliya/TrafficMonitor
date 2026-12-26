#include "stdafx.h"
#include "ClassicalTaskbarDlg.h"

#include "TaskbarPlacement.h"

bool CClassicalTaskbarDlg::ReadTaskList(CRect& rect) const
{
    if (!m_hMin || !m_hBar || ::GetParent(m_hMin) != m_hBar ||
        !::IsChild(m_hTaskbar, m_hBar) || !::GetWindowRect(m_hMin, &rect))
        return false;
    // Use the actual parent client origin, including nonzero band offsets.
    ::MapWindowPoints(nullptr, m_hBar, reinterpret_cast<POINT*>(&rect), 2);
    return !rect.IsRectEmpty();
}

CRect CClassicalTaskbarDlg::AvailableRect(const CRect& current) const
{
    CRect area{ current };
    // Preserve a shell resize in the other axis without reserving our space twice.
    if (!m_reserved.IsRectEmpty() && m_horizontal == m_taskbar_on_top_or_bottom)
    {
        if (m_horizontal && current.left == m_reserved.left && current.right == m_reserved.right)
        {
            area.left = m_original.left;
            area.right = m_original.right;
        }
        if (!m_horizontal && current.top == m_reserved.top && current.bottom == m_reserved.bottom)
        {
            area.top = m_original.top;
            area.bottom = m_original.bottom;
        }
    }
    return area;
}

CSize CClassicalTaskbarDlg::TaskbarSpace() const
{
    CRect current;
    if (ReadTaskList(current)) return AvailableRect(current).Size();
    return m_rcTaskbar.Size();
}

void CClassicalTaskbarDlg::AdjustTaskbarWndPos(bool force_adjust)
{
    CRect current;
    if (!ReadTaskList(current)) return;
    if (!force_adjust && current == m_reserved && m_horizontal == m_taskbar_on_top_or_bottom)
        return;

    const auto area = AvailableRect(current);
    const auto& settings = theApp.m_taskbar_data;
    const auto layout = TaskbarPlacement::Reserve(area, m_taskbar_on_top_or_bottom,
        settings.tbar_wnd_on_left, m_window_width, m_window_height,
        settings.horizontal_arrange && theApp.m_win_version.IsWindows7() ? DPI(1) : 0);
    CRect tasks{ layout.tasks };
    if (tasks != current && !::MoveWindow(m_hMin, tasks.left, tasks.top, tasks.Width(), tasks.Height(), TRUE))
        return;
    m_horizontal = m_taskbar_on_top_or_bottom;
    m_original = area;
    m_reserved = tasks;
    m_rect = layout.monitor;
    MoveWindow(m_rect);
}

void CClassicalTaskbarDlg::InitTaskbarWnd()
{
    if (!m_hTaskbar) return;
    m_hBar = ::FindWindowEx(m_hTaskbar, nullptr, L"ReBarWindow32", nullptr);
    if (!m_hBar) m_hBar = ::FindWindowEx(m_hTaskbar, nullptr, L"WorkerW", nullptr);
    if (!m_hBar) return;
    m_hMin = ::FindWindowEx(m_hBar, nullptr, L"MSTaskSwWClass", nullptr);
    if (!m_hMin) m_hMin = ::FindWindowEx(m_hBar, nullptr, L"MSTaskListWClass", nullptr);
}

void CClassicalTaskbarDlg::ResetTaskbarPos()
{
    CRect current;
    if (!m_reserved.IsRectEmpty() && ReadTaskList(current))
    {
        // A new Explorer layout takes precedence over any saved coordinates.
        const auto area = AvailableRect(current);
        if (area != current)
            ::MoveWindow(m_hMin, area.left, area.top, area.Width(), area.Height(), TRUE);
    }
    m_reserved.SetRectEmpty();
}

HWND CClassicalTaskbarDlg::GetParentHwnd()
{
    return m_hBar;
}

void CClassicalTaskbarDlg::CheckTaskbarOnTopOrBottom()
{
    CRect rect;
    m_taskbar_on_top_or_bottom = !::GetWindowRect(m_hTaskbar, &rect) || rect.Width() >= rect.Height();
}
