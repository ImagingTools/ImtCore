// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// 3rdParty includes
#include <duckdb.h>

// ImtCore includes
#include <imtduckdb/IDuckConnectionProvider.h>


/**
	Hands out connections to one DuckDB database in memory, which is gone with the provider.
*/
class CSimDuckConnectionProvider: virtual public imtduckdb::IDuckConnectionProvider
{
public:
	CSimDuckConnectionProvider();
	virtual ~CSimDuckConnectionProvider();

	bool IsValid() const;

	// reimplemented (imtduckdb::IDuckConnectionProvider)
	virtual std::unique_ptr<imtduckdb::IDuckConnection> CreateConnection() const override;

private:
	duckdb_database m_database = nullptr;
};

