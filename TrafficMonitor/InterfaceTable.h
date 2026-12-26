#pragma once
#include <cstddef>
#include <cstdlib>
#include <memory>

// Keep the input capacity separate from the size returned on failure. Never publish
// a partial table, including when the adapter list grows between two calls.
class InterfaceTable
{
    using Buffer = std::unique_ptr<void, decltype(&std::free)>;
    struct Slot
    {
        Buffer bytes{ nullptr, &std::free };
        DWORD capacity{};
    };
    Slot slots[2];
    unsigned current{};
public:
    MIB_IFTABLE* Get() const { return static_cast<MIB_IFTABLE*>(slots[current].bytes.get()); }

    template<class Query, class Allocate = decltype(&std::malloc)>
    bool Refresh(Query query, Allocate allocate = &std::malloc)
    {
        auto& next = slots[1 - current];
        DWORD needed = next.capacity ? next.capacity : sizeof(MIB_IFTABLE);
        for (int attempt = 0; attempt < 4; ++attempt)
        {
            if (needed > 16 * 1024 * 1024) return false;
            if (needed > next.capacity)
            {
                void* buffer = allocate(needed);
                if (!buffer) return false;
                next.bytes.reset(buffer);
                next.capacity = needed;
            }
            auto table = static_cast<MIB_IFTABLE*>(next.bytes.get());
            needed = next.capacity;
            DWORD result = query(table, &needed, FALSE);
            if (result == ERROR_INSUFFICIENT_BUFFER && needed > next.capacity) continue;
            constexpr size_t header = offsetof(MIB_IFTABLE, table);
            if (result != NO_ERROR || needed > next.capacity || needed < header ||
                table->dwNumEntries > (needed - header) / sizeof(MIB_IFROW)) return false;
            for (DWORD i = 0; i < table->dwNumEntries; ++i)
            {
                auto& row = table->table[i];
                row.bDescr[sizeof(row.bDescr) - 1] = 0;
                row.wszName[MAX_INTERFACE_NAME_LEN - 1] = 0;
                if (row.dwPhysAddrLen > sizeof(row.bPhysAddr)) return false;
            }
            current = 1 - current;
            return true;
        }
        return false;
    }
};
