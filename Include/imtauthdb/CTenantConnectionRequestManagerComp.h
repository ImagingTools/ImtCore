// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <optional>

// Qt includes
#include <QtCore/QMutex>
#include <QtSql/QSqlQuery>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/ITenantDirectory.h>
#include <imtauth/ITenantManager.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The connection codes, the connection requests and the connections of the organizations in three tables of the
	database of the organizations. A request is answered once: its answer and the connection it makes are one transaction,
	and the answer is stored only while the request is pending. The tables are made by CreateTenantConnectionsTable.sql.
*/
class CTenantConnectionRequestManagerComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::ITenantConnectionRequestManager
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTenantConnectionRequestManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantConnectionRequestManager);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the organizations", true, "DatabaseEngine");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations a request is made between", true, "TenantManager");
		I_ASSIGN(m_directoryCompPtr, "TenantDirectory", "Directory of the organizations that want to be found; without it nobody connects to an organization by its ID", false, "TenantDirectory");
		I_ASSIGN(m_connectionCodesEnabledAttrPtr, "ConnectionCodesEnabled", "Whether the organizations have connection codes; without them no code is given or accepted", true, true);
		I_ASSIGN(m_connectionCodesEnabledParamCompPtr, "ConnectionCodesEnabledParam", "Setting of the server overriding ConnectionCodesEnabled", false, "ConnectionCodesEnabledParam");
	I_END_COMPONENT;

	// reimplemented (imtauth::ITenantConnectionRequestManager)
	virtual bool AreConnectionCodesEnabled() const override;
	virtual QString GetConnectionCode(const QByteArray& tenantId) override;
	virtual bool GetAllowConnectionsByCode(const QByteArray& tenantId) override;
	virtual QString RegenerateConnectionCode(const QByteArray& tenantId) override;
	virtual bool SetAllowConnectionsByCode(const QByteArray& tenantId, bool allow) override;
	virtual QByteArray FindTenantByConnectionCode(const QString& connectionCode) const override;
	virtual QByteArray CreateConnectionRequest(
				const QByteArray& sourceTenantId,
				const QString& connectionCode,
				const QString& message = QString(),
				QString* errorMessagePtr = nullptr) override;
	virtual QByteArray CreateConnectionRequestToTenant(
				const QByteArray& sourceTenantId,
				const QByteArray& targetTenantId,
				const QString& message = QString(),
				QString* errorMessagePtr = nullptr) override;
	virtual QByteArray ApproveConnectionRequest(const QByteArray& requestId, const QByteArray& approvingTenantId) override;
	virtual bool RejectConnectionRequest(const QByteArray& requestId, const QByteArray& tenantId) override;
	virtual bool CancelConnectionRequest(const QByteArray& requestId, const QByteArray& tenantId) override;
	virtual QByteArrayList GetConnectionRequestIds(const QByteArray& tenantId) const override;
	virtual bool GetConnectionRequest(const QByteArray& requestId, imtauth::TenantConnectionRequest& request) const override;
	virtual QByteArrayList GetConnectionIds(const QByteArray& tenantId) const override;
	virtual QByteArrayList GetConnectedTenantIds(const QByteArray& tenantId) const override;
	virtual bool GetConnection(const QByteArray& connectionId, imtauth::TenantConnection& connection) const override;
	virtual bool RemoveConnection(const QByteArray& connectionId, const QByteArray& tenantId) override;
	virtual bool AreConnected(const QByteArray& tenantId, const QByteArray& otherTenantId) const override;
	virtual QByteArray EnsureConnection(const QByteArray& tenantId, const QByteArray& otherTenantId) override;

private:
	QByteArray Refuse(const QString& reason, QString* errorMessagePtr) const;
	QByteArray CreateRequest(
				const QByteArray& sourceTenantId,
				const QByteArray& targetTenantId,
				const QString& connectionCode,
				const QString& message,
				QString* errorMessagePtr);

	/**
		The code of the organization, made at its first use.
		\return False if it could not be made or read, or if the connection codes are switched off.
	*/
	bool ReadConnectionCode(const QByteArray& tenantId, QString& connectionCode, bool& isAllowed) const;

	/**
		Store the answer of a pending request.
		\return False if it is not pending any more or could not be written.
	*/
	bool CloseRequest(const QByteArray& requestId, imtauth::TenantConnectionRequest::Status status) const;
	void PublishAnswer(const imtauth::TenantConnectionRequest& request, imtauth::TenantConnectionRequest::Status status);

	/**
		The connection of the two organizations, an active one first; empty ID when there is none.
		\return False if the connections could not be read.
	*/
	bool FindConnection(const QByteArray& tenantId, const QByteArray& otherTenantId, QByteArray& connectionId, bool& isActive) const;

	/**
		Connect the organizations, or activate the connection they had. Call it with \c m_changeMutex locked.
		\return The connection, empty when it could not be made.
	*/
	QByteArray Connect(const QByteArray& tenantId, const QByteArray& otherTenantId) const;

	bool EnsureTables() const;

	/**
		\return The rows, or nothing if they could not be read.
	*/
	std::optional<QSqlQuery> Select(const QString& statement) const;
	bool Exec(const QString& statement, int* affectedRowsPtr = nullptr) const;
	QByteArrayList SelectIds(const QString& statement) const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantDirectory, m_directoryCompPtr);
	I_ATTR(bool, m_connectionCodesEnabledAttrPtr);
	I_REF(iprm::IEnableableParam, m_connectionCodesEnabledParamCompPtr);

	// The requests and the connections are looked for and written by one change at a time
	QMutex m_changeMutex;

	mutable QMutex m_tableMutex;
	mutable bool m_areTablesReady = false;
};


} // namespace imtauthdb
