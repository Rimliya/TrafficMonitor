#pragma once
#include <algorithm>
#include <windef.h>

// Coordinates are in the parent rebar's client space. Keep the task list and
// the monitor disjoint, including at the trailing edge next to the notification area.
namespace TaskbarPlacement
{
    struct Layout { RECT tasks, monitor; };

    inline Layout Reserve(RECT area, bool horizontal, bool leading, int width, int height,
                          int verticalOffset = 0)
    {
        Layout result{ area, {} };
        const auto w = area.right - area.left, h = area.bottom - area.top;
        if (w <= (horizontal ? 1 : 0) || h <= (horizontal ? 0 : 1) || width <= 0 || height <= 0)
            return result;
        width = (std::min<LONG>)(width, w - (horizontal ? 1 : 0));
        height = (std::min<LONG>)(height, h - (horizontal ? 0 : 1));
        auto& tasks = result.tasks;
        auto& monitor = result.monitor;
        if (horizontal)
        {
            monitor.left = leading ? area.left : area.right - width;
            monitor.top = area.top + std::clamp<LONG>((h - height) / 2 + verticalOffset, 0, h - height);
            if (leading) tasks.left += width;
            else tasks.right -= width;
        }
        else
        {
            monitor.top = leading ? area.top : area.bottom - height;
            monitor.left = area.left + (w - width) / 2;
            if (leading) tasks.top += height;
            else tasks.bottom -= height;
        }
        monitor.right = monitor.left + width;
        monitor.bottom = monitor.top + height;
        return result;
    }
}
