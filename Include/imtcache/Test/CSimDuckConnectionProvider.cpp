// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcache/Test/CSimDuckConnectionProvider.h>


// ImtCore includes
#include <imtduckdb/CDuckConnectionEngine.h>


CSimDuckConnectionProvider::CSimDuckConnectionProvider()
{
	if (duckdb_open(nullptr, &m_database) != DuckDBSuccess){
		m_database = nullptr;
	}
}


CSimDuckConnectionProvider::~CSimDuckConnectionProvider()
{
	if (m_database != nullptr){
		duckdb_close(&m_database);
	}
}


bool CSimDuckConnectionProvider::IsValid() const
{
	return m_database != nullptr;
}


// reimplemented (imtduckdb::IDuckConnectionProvider)

std::unique_ptr<imtduckdb::IDuckConnection> CSimDuckConnectionProvider::CreateConnection() const
{
	duckdb_connection connection = nullptr;
	if (m_database == nullptr || duckdb_connect(m_database, &connection) != DuckDBSuccess){
		return nullptr;
	}

	return std::make_unique<imtduckdb::CDuckConnectionEngine>(connection);
}

