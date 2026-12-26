#include "stdafx.h"
#include "AdapterCommon.h"
#include <memory>


CAdapterCommon::CAdapterCommon()
{
}


CAdapterCommon::~CAdapterCommon()
{
}

bool CAdapterCommon::GetAdapterInfo(vector<NetWorkConection>& adapters)
{
    // The adapter list can change between the size probe and the actual read.
    // Limit retries, release storage on every exit and keep the caller's previous list on failure.
    std::unique_ptr<BYTE[]> buffer;
    ULONG capacity = 0;
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        ULONG bytes = capacity;
        auto head = reinterpret_cast<PIP_ADAPTER_INFO>(buffer.get());
        const auto result = GetAdaptersInfo(head, &bytes);
        if (result == ERROR_BUFFER_OVERFLOW && bytes > capacity && bytes <= 16 * 1024 * 1024)
        {
            buffer.reset(new (std::nothrow) BYTE[bytes]);
            if (!buffer) return false;
            capacity = bytes;
            continue;
        }
        if (result != ERROR_SUCCESS && result != ERROR_NO_DATA) return false;

        vector<NetWorkConection> next;
        if (result == ERROR_SUCCESS)
        {
            for (auto adapter = head; adapter; adapter = adapter->Next)
            {
                auto& connection = next.emplace_back();
                connection.description = adapter->Description;
                connection.ip_address = CCommon::StrToUnicode(adapter->IpAddressList.IpAddress.String);
                connection.subnet_mask = CCommon::StrToUnicode(adapter->IpAddressList.IpMask.String);
                connection.default_gateway = CCommon::StrToUnicode(adapter->GatewayList.IpAddress.String);
            }
        }
        if (next.empty())
            next.emplace_back().description = CCommon::UnicodeToStr(CCommon::LoadText(L"<", IDS_NO_CONNECTION, L">"));
        adapters.swap(next);
        return true;
    }
    return false;
}

void CAdapterCommon::RefreshIpAddress(vector<NetWorkConection>& adapters)
{
	vector<NetWorkConection> adapters_tmp;
	GetAdapterInfo(adapters_tmp);
	for (const auto& adapter_tmp : adapters_tmp)
	{
		for (auto& adapter : adapters)
		{
			if (adapter_tmp.description == adapter.description)
			{
				adapter.ip_address = adapter_tmp.ip_address;
				adapter.subnet_mask = adapter_tmp.subnet_mask;
				adapter.default_gateway = adapter_tmp.default_gateway;
			}
		}
	}
}

void CAdapterCommon::GetIfTableInfo(vector<NetWorkConection>& adapters, MIB_IFTABLE* pIfTable)
{
	//依次在IfTable里查找每个连接
	for (size_t i{}; i < adapters.size(); i++)
	{
		if (adapters[i].description.empty())
			continue;
		int index;
		index = FindConnectionInIfTable(adapters[i].description, pIfTable);
		if (index == -1)		//如果使用精确匹配的方式没有找到，则采用模糊匹配的方式再查找一次
			index = FindConnectionInIfTableFuzzy(adapters[i].description, pIfTable);
		if (index < 0 || static_cast<DWORD>(index) >= pIfTable->dwNumEntries)
		{
			adapters[i].index = -1;
			continue;
		}
		adapters[i].index = index;
		adapters[i].in_bytes = pIfTable->table[index].dwInOctets;
		adapters[i].out_bytes = pIfTable->table[index].dwOutOctets;
		adapters[i].description_2 = (const char*)pIfTable->table[index].bDescr;
	}
}

void CAdapterCommon::GetAllIfTableInfo(vector<NetWorkConection>& adapters, MIB_IFTABLE * pIfTable)
{
	vector<NetWorkConection> adapters_tmp;
	GetAdapterInfo(adapters_tmp);		//获取IP地址
	adapters.clear();
	for (size_t i{}; i < pIfTable->dwNumEntries; i++)
	{
		NetWorkConection connection;
		connection.description = connection.description_2 = (const char*)pIfTable->table[i].bDescr;
		connection.index = i;
		connection.in_bytes = pIfTable->table[i].dwInOctets;
		connection.out_bytes = pIfTable->table[i].dwOutOctets;
		for (size_t j{}; j < adapters_tmp.size(); j++)
		{
			if (connection.description.find(adapters_tmp[j].description) != string::npos)
			{
				connection.ip_address = adapters_tmp[j].ip_address;
				connection.subnet_mask = adapters_tmp[j].subnet_mask;
				connection.default_gateway = adapters_tmp[j].default_gateway;
				break;
			}
		}
		adapters.push_back(connection);
	}
}

int CAdapterCommon::FindConnectionInIfTable(string connection, MIB_IFTABLE* pIfTable)
{
	for (size_t i{}; i < pIfTable->dwNumEntries; i++)
	{
		string descr = (const char*)pIfTable->table[i].bDescr;
		if (descr == connection)
			return i;
	}
	return -1;
}

int CAdapterCommon::FindConnectionInIfTableFuzzy(string connection, MIB_IFTABLE* pIfTable)
{
	for (size_t i{}; i < pIfTable->dwNumEntries; i++)
	{
		string descr = (const char*)pIfTable->table[i].bDescr;
		size_t index;
		//在较长的字符串里查找较短的字符串
		if (descr.size() >= connection.size())
			index = descr.find(connection);
		else
			index = connection.find(descr);
		if (index != wstring::npos)
			return i;
	}
	//如果还是没有找到，则使用字符串匹配算法查找
	double max_degree{};
	int best_index{ -1 };
	for (size_t i{}; i < pIfTable->dwNumEntries; i++)
	{
		string descr = (const char*)pIfTable->table[i].bDescr;
		double degree = CCommon::StringSimilarDegree_LD(descr, connection);
		if (degree > max_degree)
		{
			max_degree = degree;
			best_index = i;
		}
	}
	return best_index;
}
