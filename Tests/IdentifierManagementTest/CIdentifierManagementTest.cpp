// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CIdentifierManagementTest.h"


// Qt includes
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <ilog/CMessage.h>
#include <iprm/TParamsPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CRole.h>
#include <imtauth/CRoleDocumentValidatorComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauthdb/IdentifierKeyColumn.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imtbase/IComplexCollectionFilter.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/imtdb.h>


namespace
{


/**
	Users or roles in memory, selected like the SQL collections: FO_EQUAL compares exactly, FO_STARTS_WITH treats '%' and
	'_' as wildcards and ignores the case (LIKE / ILIKE). "Id" is the login of a user, "ProductId" the product of a role,
	"LoginKey", "MailKey" and "RoleIdKey" the key columns of imtauthdb::IdentifierKeyColumn, "Mail" the e-mail of a user.
*/
class CTestCollection: public imtbase::CObjectCollectionBase
{
public:
	bool m_isFilterSupported = true;
	bool m_isSelectionFailing = false;
	/// False: a collection without the key columns, like a table the key column was not added to
	bool m_hasKeyColumns = true;
	QSet<QByteArray> m_unreadableIds;

	QByteArray AddUser(const QByteArray& objectId, const QByteArray& login, const QString& mail = QString())
	{
		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid(objectId);
		user.SetId(login);
		user.SetName(QString::fromUtf8(login));
		user.SetMail(mail);

		return InsertNewObject("User", QString::fromUtf8(login), QString(), &user, objectId);
	}

	QByteArray AddRole(const QByteArray& objectId, const QByteArray& productId, const QByteArray& roleId)
	{
		imtauth::CIdentifiableRoleInfo role;
		role.SetObjectUuid(objectId);
		role.SetProductId(productId);
		role.SetRoleId(roleId);

		return InsertNewObject("Role", QString::fromUtf8(roleId), QString(), &role, objectId);
	}

	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override
	{
		if (m_unreadableIds.contains(objectId)){
			return false;
		}

		return imtbase::CObjectCollectionBase::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
	}

	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override
	{
		if (m_isSelectionFailing){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, "connection lost", "CTestCollection")));
			}

			return Ids();
		}

		const Ids allIds = imtbase::CObjectCollectionBase::GetElementIds(0, -1, nullptr, logPtr);
		iprm::TParamsPtr<imtbase::IComplexCollectionFilter> filterPtr(selectionParamsPtr, "ComplexFilter", false);
		if (!filterPtr.IsValid() || !m_isFilterSupported){
			return allIds.mid(offset, count);
		}

		Ids retVal;
		for (const QByteArray& objectId : allIds){
			if (Matches(objectId, filterPtr->GetFilterExpression())){
				retVal.append(objectId);
			}
		}

		return retVal.mid(offset, count);
	}

protected:
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& typeId) const override
	{
		if (typeId == "Role"){
			return new imtauth::CIdentifiableRoleInfo;
		}

		return new imtauth::CIdentifiableUserInfo;
	}

private:
	QString GetColumn(const QByteArray& objectId, const QByteArray& columnId) const
	{
		DataPtr dataPtr;
		if (!imtbase::CObjectCollectionBase::GetObjectData(objectId, dataPtr)){
			return QString();
		}

		const imtauth::IUserInfo* userPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
		if (userPtr != nullptr && columnId == "Id"){
			return QString::fromUtf8(userPtr->GetId());
		}

		if (userPtr != nullptr && columnId == imtauth::UserIdentifiers::s_loginKeyColumn){
			return m_hasKeyColumns ? imtauth::UserIdentifiers::CreateIdentifierKey(userPtr->GetId()) : QString();
		}

		if (userPtr != nullptr && columnId == "Mail"){
			return userPtr->GetMail();
		}

		if (userPtr != nullptr && columnId == imtauth::UserIdentifiers::s_mailKeyColumn){
			return m_hasKeyColumns ? imtauth::UserIdentifiers::CreateMailKey(userPtr->GetMail()) : QString();
		}

		const imtauth::IRole* rolePtr = dynamic_cast<const imtauth::IRole*>(dataPtr.GetPtr());
		if (rolePtr != nullptr && columnId == "ProductId"){
			return QString::fromUtf8(rolePtr->GetProductId());
		}

		if (rolePtr != nullptr && columnId == "RoleId"){
			return QString::fromUtf8(rolePtr->GetRoleId());
		}

		if (rolePtr != nullptr && columnId == imtauth::UserIdentifiers::s_roleIdKeyColumn){
			return m_hasKeyColumns ? imtauth::UserIdentifiers::CreateIdentifierKey(rolePtr->GetRoleId()) : QString();
		}

		if (columnId == "DocumentId"){
			return QString::fromUtf8(objectId);
		}

		return QString();
	}

	bool Matches(const QByteArray& objectId, const imtbase::IComplexCollectionFilter::FilterExpression& expression) const
	{
		QList<bool> results;
		for (const imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : expression.fieldFilters){
			const QString value = GetColumn(objectId, fieldFilter.fieldId);
			const QString filterValue = fieldFilter.filterValue.toString();
			if (fieldFilter.filterOperation == imtbase::IComplexCollectionFilter::FO_STARTS_WITH){
				QString pattern = QRegularExpression::escape(filterValue);
				pattern.replace(QStringLiteral("%"), QStringLiteral(".*")).replace(QStringLiteral("_"), QStringLiteral("."));
				results << QRegularExpression(QStringLiteral("^") + pattern, QRegularExpression::CaseInsensitiveOption).match(value).hasMatch();
			}
			else if (fieldFilter.filterOperation == imtbase::IComplexCollectionFilter::FO_NOT_EQUAL){
				results << (value != filterValue);
			}
			else{
				results << (value == filterValue);
			}
		}

		for (const imtbase::IComplexCollectionFilter::FilterExpression& nested : expression.filterExpressions){
			results << Matches(objectId, nested);
		}

		if (expression.logicalOperation == imtbase::IComplexCollectionFilter::LO_OR){
			return results.contains(true);
		}

		return !results.contains(false);
	}
};


/// The UUID of a test row: valid in a UUID column, and sorted like \a number
QString RowUuid(int number)
{
	return QStringLiteral("00000000-0000-0000-0000-%1").arg(number, 12, 10, QLatin1Char('0'));
}


/**
	Engine on one connection to a test database.
*/
class CDatabaseEngine: virtual public imtdb::IDatabaseEngine
{
public:
	CDatabaseEngine(const QString& connectionName, const QByteArray& driverId)
		:m_connectionName(connectionName),
		m_driverId(driverId)
	{
	}

	bool Exec(const QByteArray& queryString) const
	{
		QSqlError error;
		ExecSqlQuery(queryString, &error);

		return error.type() == QSqlError::NoError;
	}

	// reimplemented (imtdb::IDatabaseEngine)
	virtual bool BeginTransaction() const override
	{
		m_isTransactionActive = QSqlDatabase::database(m_connectionName).transaction();

		return m_isTransactionActive;
	}

	virtual bool FinishTransaction() const override
	{
		m_isTransactionActive = false;

		return QSqlDatabase::database(m_connectionName).commit();
	}

	virtual bool CancelTransaction() const override
	{
		m_isTransactionActive = false;

		return QSqlDatabase::database(m_connectionName).rollback();
	}

	virtual bool IsTransactionActive() const override
	{
		return m_isTransactionActive;
	}

	virtual QByteArray GetDatabaseDriverId() const override
	{
		return m_driverId;
	}

	virtual QSqlQuery ExecSqlQuery(const QByteArray& queryString, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		return ExecSqlQuery(queryString, QVariantMap(), sqlError, isForwardOnly);
	}

	virtual QSqlQuery ExecSqlQuery(const QByteArray& queryString, const QVariantMap& /*bindValues*/, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		QSqlQuery query(QSqlDatabase::database(m_connectionName));
		query.setForwardOnly(isForwardOnly);
		query.exec(QString::fromUtf8(queryString));
		if (sqlError != nullptr){
			*sqlError = query.lastError();
		}

		return query;
	}

	virtual QSqlQuery ExecSqlQueryFromFile(const QString& /*filePath*/, QSqlError* sqlError = nullptr, bool /*isForwardOnly*/ = false) const override
	{
		if (sqlError != nullptr){
			*sqlError = QSqlError(QStringLiteral("No files"), QString(), QSqlError::UnknownError);
		}

		return QSqlQuery();
	}

	virtual QSqlQuery ExecSqlQueryFromFile(const QString& filePath, const QVariantMap& /*bindValues*/, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		return ExecSqlQueryFromFile(filePath, sqlError, isForwardOnly);
	}

private:
	QString m_connectionName;
	mutable bool m_isTransactionActive = false;
	QByteArray m_driverId;
};


} // namespace


void CIdentifierManagementTest::testLogin_CaseIsIgnored()
{
	CTestCollection users;
	users.AddUser("1", "Admin");
	users.AddUser("2", "operator");

	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, "admin"), QByteArrayList({"1"}));
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, "ADMIN"), QByteArrayList({"1"}));
	QVERIFY(imtauth::UserIdentifiers::FindUsersByLogin(users, "adm").isEmpty());

	QString errorMessage;
	QVERIFY(!imtauth::UserIdentifiers::IsLoginAvailable(users, "admin", "new", errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	QVERIFY(!imtauth::UserIdentifiers::IsLoginAvailable(users, "OPERATOR", "new", errorMessage));
	QVERIFY(imtauth::UserIdentifiers::IsLoginAvailable(users, "engineer", "new", errorMessage));

	// A user may keep or change the case of its own login
	QVERIFY(imtauth::UserIdentifiers::IsLoginAvailable(users, "ADMIN", "1", errorMessage));
	QVERIFY(!imtauth::UserIdentifiers::IsLoginAvailable(users, "Operator", "1", errorMessage));
}


void CIdentifierManagementTest::testLogin_WildcardsAndPrefixes()
{
	CTestCollection users;
	users.AddUser("1", "john_doe");
	users.AddUser("2", "johnxdoe");
	users.AddUser("3", "john_doe2");
	users.AddUser("4", "a%b");

	// '_' matches any character in the selection; only the exact login counts
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, "JOHN_DOE"), QByteArrayList({"1"}));
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, "a%b"), QByteArrayList({"4"}));
	QVERIFY(imtauth::UserIdentifiers::FindUsersByLogin(users, "a%").isEmpty());
}


void CIdentifierManagementTest::testLogin_NonAsciiAndBackslash()
{
	// SQLite LIKE would miss "Админ" (it folds ASCII letters only), PostgreSQL ILIKE "DOMAIN\Admin" (the backslash
	// escapes). The key compares exactly, so neither rule is involved.
	CTestCollection users;
	users.AddUser("1", QStringLiteral("Админ").toUtf8());
	users.AddUser("2", "DOMAIN\\Admin");
	users.AddUser("3", QStringLiteral("ΣΊΣΥΦΟΣ").toUtf8());

	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, QStringLiteral("админ").toUtf8()), QByteArrayList({"1"}));
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, "domain\\admin"), QByteArrayList({"2"}));
	// Case folding, not lower case: the final sigma of "σίσυφος" is the same letter
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, QStringLiteral("σίσυφος").toUtf8()), QByteArrayList({"3"}));
	QVERIFY(imtauth::UserIdentifiers::FindUsersByLogin(users, "domainadmin").isEmpty());

	QString errorMessage;
	QVERIFY(!imtauth::UserIdentifiers::IsLoginAvailable(users, QStringLiteral("АДМИН").toUtf8(), "new", errorMessage));
	QVERIFY(!imtauth::UserIdentifiers::IsLoginAvailable(users, "Domain\\ADMIN", "new", errorMessage));
	QVERIFY(imtauth::UserIdentifiers::IsLoginAvailable(users, "domain\\admin", "2", errorMessage));
}


void CIdentifierManagementTest::testLogin_CollectionWithoutKeyColumn()
{
	// A collection without the key column still finds the exact login
	CTestCollection users;
	users.m_hasKeyColumns = false;
	users.AddUser("1", "Admin");

	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, "Admin"), QByteArrayList({"1"}));
	QString errorMessage;
	QVERIFY(!imtauth::UserIdentifiers::IsLoginAvailable(users, "Admin", "new", errorMessage));
}


void CIdentifierManagementTest::testLogin_CollectionIgnoringTheFilter()
{
	CTestCollection users;
	users.m_isFilterSupported = false;
	users.AddUser("1", "Admin");
	users.AddUser("2", "operator");

	// Every id comes back; the loaded logins decide
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByLogin(users, "admin"), QByteArrayList({"1"}));
	QString errorMessage;
	QVERIFY(imtauth::UserIdentifiers::IsLoginAvailable(users, "engineer", "new", errorMessage));
}


void CIdentifierManagementTest::testLogin_FailedReadsRefuse()
{
	CTestCollection users;
	users.AddUser("1", "Admin");

	// A failed selection is no free login
	users.m_isSelectionFailing = true;
	bool isRead = true;
	QVERIFY(imtauth::UserIdentifiers::FindUsersByLogin(users, "engineer", &isRead).isEmpty());
	QVERIFY(!isRead);
	QString errorMessage;
	QVERIFY(!imtauth::UserIdentifiers::IsLoginAvailable(users, "engineer", "new", errorMessage));
	users.m_isSelectionFailing = false;

	// A candidate that cannot be loaded may be the user with the login
	users.m_unreadableIds.insert("1");
	QVERIFY(imtauth::UserIdentifiers::FindUsersByLogin(users, "admin", &isRead).isEmpty());
	QVERIFY(!isRead);
	QVERIFY(!imtauth::UserIdentifiers::IsLoginAvailable(users, "admin", "new", errorMessage));
	QVERIFY(imtauth::UserIdentifiers::IsLoginAvailable(users, "engineer", "new", errorMessage));
}


void CIdentifierManagementTest::testMail_CaseIsIgnoredAndUnique()
{
	CTestCollection users;
	users.AddUser("1", "anna", QStringLiteral("Anna@Example.com"));
	users.AddUser("2", "boris", QStringLiteral("Борис@пример.рф"));
	users.AddUser("3", "carl");

	QCOMPARE(imtauth::UserIdentifiers::FindUsersByMail(users, QStringLiteral("anna@example.COM")), QByteArrayList({"1"}));
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByMail(users, QStringLiteral("БОРИС@ПРИМЕР.РФ")), QByteArrayList({"2"}));
	QVERIFY(imtauth::UserIdentifiers::FindUsersByMail(users, QStringLiteral("anna@example")).isEmpty());
	// No e-mail is no key: the users without one are not found by an empty one
	QVERIFY(imtauth::UserIdentifiers::FindUsersByMail(users, QString()).isEmpty());

	QString errorMessage;
	QVERIFY(!imtauth::UserIdentifiers::IsMailAvailable(users, QStringLiteral("ANNA@example.com"), "new", errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	QVERIFY(!imtauth::UserIdentifiers::IsMailAvailable(users, QStringLiteral("anna@example.com"), "3", errorMessage));
	// The owner keeps its e-mail, in any case; several users may have none
	QVERIFY(imtauth::UserIdentifiers::IsMailAvailable(users, QStringLiteral("anna@EXAMPLE.com"), "1", errorMessage));
	QVERIFY(imtauth::UserIdentifiers::IsMailAvailable(users, QString(), "new", errorMessage));
	QVERIFY(imtauth::UserIdentifiers::IsMailAvailable(users, QStringLiteral("dora@example.com"), "new", errorMessage));
}


void CIdentifierManagementTest::testMail_CollectionIgnoringTheFilter()
{
	CTestCollection users;
	users.m_isFilterSupported = false;
	users.AddUser("1", "anna", QStringLiteral("anna@example.com"));
	users.AddUser("2", "boris", QStringLiteral("boris@example.com"));

	// Every id comes back; the loaded e-mails decide
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByMail(users, QStringLiteral("Boris@example.com")), QByteArrayList({"2"}));
	QCOMPARE(imtauth::UserIdentifiers::FindUserBySignInName(users, "Boris@example.com"), QByteArrayLiteral("2"));
	QCOMPARE(imtauth::UserIdentifiers::FindUserBySignInName(users, "anna"), QByteArrayLiteral("1"));

	// Without the key column the exact e-mail is still found
	users.m_isFilterSupported = true;
	users.m_hasKeyColumns = false;
	QCOMPARE(imtauth::UserIdentifiers::FindUsersByMail(users, QStringLiteral("anna@example.com")), QByteArrayList({"1"}));
}


void CIdentifierManagementTest::testSignInName_LoginBeforeMail()
{
	CTestCollection users;
	users.AddUser("1", "anna", QStringLiteral("anna@example.com"));
	// A login that is the e-mail of another account
	users.AddUser("2", "boris@example.com", QStringLiteral("boris.private@example.com"));
	users.AddUser("3", "boris", QStringLiteral("Boris@Example.com"));
	// Two accounts with one e-mail, given before e-mails were unique
	users.AddUser("4", "carl", QStringLiteral("team@example.com"));
	users.AddUser("5", "dora", QStringLiteral("team@example.com"));

	QCOMPARE(imtauth::UserIdentifiers::FindUserBySignInName(users, "anna"), QByteArrayLiteral("1"));
	QCOMPARE(imtauth::UserIdentifiers::FindUserBySignInName(users, "ANNA@example.com"), QByteArrayLiteral("1"));
	// The login comes first, in its exact spelling
	QCOMPARE(imtauth::UserIdentifiers::FindUserBySignInName(users, "boris@example.com"), QByteArrayLiteral("2"));
	QCOMPARE(imtauth::UserIdentifiers::FindUserBySignInName(users, "BORIS@example.com"), QByteArrayLiteral("3"));
	// A login is never compared as an e-mail, and an e-mail of several accounts names none
	QVERIFY(imtauth::UserIdentifiers::FindUserBySignInName(users, "Anna").isEmpty());
	QVERIFY(imtauth::UserIdentifiers::FindUserBySignInName(users, "team@example.com").isEmpty());
	QVERIFY(imtauth::UserIdentifiers::FindUserBySignInName(users, "nobody@example.com").isEmpty());
	QVERIFY(imtauth::UserIdentifiers::FindUserBySignInName(users, QByteArray()).isEmpty());
}


void CIdentifierManagementTest::testSignInName_FailedReadsFindNobody()
{
	CTestCollection users;
	users.AddUser("1", "anna", QStringLiteral("team@example.com"));
	users.AddUser("2", "boris", QStringLiteral("team.lead@example.com"));

	users.m_isSelectionFailing = true;
	bool isRead = true;
	QVERIFY(imtauth::UserIdentifiers::FindUserBySignInName(users, "anna", &isRead).isEmpty());
	QVERIFY(!isRead);
	QString errorMessage;
	QVERIFY(!imtauth::UserIdentifiers::IsMailAvailable(users, QStringLiteral("new@example.com"), "new", errorMessage));
	users.m_isSelectionFailing = false;

	// The only readable owner of an e-mail is not trusted while another candidate cannot be read
	users.AddUser("3", "carl", QStringLiteral("Team.Lead@example.com"));
	users.m_unreadableIds.insert("3");
	QVERIFY(imtauth::UserIdentifiers::FindUserBySignInName(users, "team.lead@example.com", &isRead).isEmpty());
	QVERIFY(!isRead);
	QVERIFY(!imtauth::UserIdentifiers::IsMailAvailable(users, QStringLiteral("team.lead@example.com"), "2", errorMessage));

	// A readable exact login is found
	QCOMPARE(imtauth::UserIdentifiers::FindUserBySignInName(users, "boris", &isRead), QByteArrayLiteral("2"));
}


void CIdentifierManagementTest::testRoleId_UniqueInProduct()
{
	CTestCollection roles;
	roles.AddRole("1", "puma", "Administrator");
	roles.AddRole("2", "other", "Operator");

	auto check = [&roles](const QByteArray& objectId, const QByteArray& roleId, const QByteArray& productId){
		QString errorMessage;
		return imtauth::CRoleDocumentValidatorComp::CheckRoleIdUnique(roles, objectId, roleId, productId, QByteArray(), imtbase::TenantType(), errorMessage);
	};

	QVERIFY(!check("new", "administrator", "puma"));
	QVERIFY(!check("new", "ADMINISTRATOR", "puma"));
	QVERIFY(check("new", "Operator", "puma"));
	QVERIFY(check("new", "Administrator", "other"));
	QVERIFY(check("new", "Admin", "puma"));
	// The role itself may change the case of its ID
	QVERIFY(check("1", "ADMINISTRATOR", "puma"));

	// A collection ignoring the filter: roles of other products do not count
	roles.m_isFilterSupported = false;
	QVERIFY(check("new", "Operator", "puma"));
	QVERIFY(!check("new", "administrator", "puma"));

	// Roles that cannot be read are no free ID
	roles.m_isFilterSupported = true;
	roles.m_isSelectionFailing = true;
	QVERIFY(!check("new", "Engineer", "puma"));
	roles.m_isSelectionFailing = false;
	roles.m_unreadableIds.insert("1");
	QVERIFY(!check("new", "administrator", "puma"));
	QVERIFY(check("new", "Engineer", "puma"));
	roles.m_unreadableIds.clear();

	// Non-ASCII letters and backslashes: the key compares exactly
	roles.AddRole("3", "puma", QStringLiteral("Оператор").toUtf8());
	roles.AddRole("4", "puma", "Plant\\Operator");
	QVERIFY(!check("new", QStringLiteral("оператор").toUtf8(), "puma"));
	QVERIFY(!check("new", "plant\\operator", "puma"));
	QVERIFY(check("new", "plant\\operator", "other"));
	QVERIFY(check("4", "PLANT\\OPERATOR", "puma"));
}


void CIdentifierManagementTest::testKeyColumn_data()
{
	QTest::addColumn<QString>("driverId");

	QTest::newRow("SQLite") << QStringLiteral("QSQLITE");
	QTest::newRow("PostgreSQL") << QStringLiteral("QPSQL");
}


void CIdentifierManagementTest::testKeyColumn()
{
	QFETCH(QString, driverId);

	const bool isSqlite = driverId == QStringLiteral("QSQLITE");
	if (!isSqlite && qEnvironmentVariableIsEmpty("TEST_PG_HOST")){
		QSKIP("TEST_PG_HOST is not set");
	}

	const QString connectionName = QUuid::createUuid().toString(QUuid::WithoutBraces);
	{
		QSqlDatabase database = QSqlDatabase::addDatabase(driverId, connectionName);
		if (isSqlite){
			database.setDatabaseName(QStringLiteral(":memory:"));
		}
		else{
			const QString databaseName = qEnvironmentVariable("TEST_PG_DATABASE", QStringLiteral("identifiers_test"));
			QVERIFY2(databaseName.endsWith(QStringLiteral("_test")), "TEST_PG_DATABASE must end with _test");

			database.setHostName(qEnvironmentVariable("TEST_PG_HOST"));
			database.setPort(qEnvironmentVariableIntValue("TEST_PG_PORT") > 0 ? qEnvironmentVariableIntValue("TEST_PG_PORT") : 5432);
			database.setUserName(qEnvironmentVariable("TEST_PG_USER", QStringLiteral("postgres")));
			database.setPassword(qEnvironmentVariable("TEST_PG_PASSWORD"));
			database.setDatabaseName(databaseName);
		}
		QVERIFY2(database.open(), qPrintable(database.lastError().text()));

		// The columns of CreateCollectionTable.sql that the key column uses
		CDatabaseEngine engine(connectionName, driverId.toUtf8());
		QVERIFY(engine.Exec(R"(DROP TABLE IF EXISTS "KeyColumnTestUsers")"));
		QVERIFY(engine.Exec(isSqlite
					? R"(CREATE TABLE "KeyColumnTestUsers" ("Id" TEXT PRIMARY KEY, "DocumentId" TEXT NOT NULL, "Document" TEXT NOT NULL, "State" TEXT))"
					: R"(CREATE TABLE "KeyColumnTestUsers" ("Id" UUID PRIMARY KEY, "DocumentId" UUID NOT NULL, "Document" jsonb NOT NULL, "State" TEXT))"));

		// Revisions written before the key column existed
		auto insert = [&engine](int row, int user, const QString& document, const char* state){
			return engine.Exec(QStringLiteral(R"(INSERT INTO "KeyColumnTestUsers" VALUES ('%1', '%2', '%3', '%4'))")
						.arg(RowUuid(row), RowUuid(100 + user), document, QString::fromLatin1(state)).toUtf8());
		};
		QVERIFY(insert(1, 1, QStringLiteral(R"({"Id": "Админ"})"), "Active"));
		QVERIFY(insert(2, 2, QStringLiteral(R"({"Id": "DOMAIN\\Admin"})"), "Active"));
		QVERIFY(insert(3, 3, QStringLiteral(R"({"Id": "operator"})"), "InActive"));
		// Two accounts that differ only in case, made before the check, and a second revision of one account
		QVERIFY(insert(5, 5, QStringLiteral(R"({"Id": "админ"})"), "Active"));
		QVERIFY(insert(6, 3, QStringLiteral(R"({"Id": "Operator"})"), "Active"));
		if (isSqlite){
			// PostgreSQL keeps no document that is not JSON
			QVERIFY(insert(4, 4, QStringLiteral("not json"), "Active"));
		}
		const int unreadableCount = isSqlite ? 1 : 0;

		QString errorMessage;
		QStringList warnings;
		auto migrate = [&](const QByteArray& table, const QString& key, const QString& field, const QString& bindings = QString(), bool isWriteGuarded = true){
			if (!engine.BeginTransaction()){
				return false;
			}
			if (imtauthdb::IdentifierKeyColumn::EnsureKeyColumn(
						engine, QByteArray(), table, isSqlite, key, field, errorMessage, warnings, bindings, isWriteGuarded)
					&& engine.FinishTransaction()){
				return true;
			}
			engine.CancelTransaction();
			return false;
		};
		QVERIFY2(migrate("KeyColumnTestUsers", "LoginKey", "Id"), qPrintable(errorMessage));
		// The unreadable document, and one key with two accounts ("Админ" / "админ"; "operator" is one account)
		QCOMPARE(warnings.size(), unreadableCount + 1);
		QVERIFY(warnings.last().startsWith(QStringLiteral("1 identifiers")));

		// Neither LIKE on SQLite (ASCII only) nor ILIKE on PostgreSQL (backslash escapes) is involved
		auto findRows = [&engine](const QByteArray& login){
			const QString key = imtdb::SqlEncode(imtauth::UserIdentifiers::CreateIdentifierKey(login));
			QSqlQuery query = engine.ExecSqlQuery(QStringLiteral(R"(SELECT "Id" FROM "KeyColumnTestUsers" WHERE "LoginKey" = '%1' ORDER BY "Id")").arg(key).toUtf8());
			QStringList rowIds;
			while (query.next()){
				rowIds << imtdb::VariantToByteArray(query.value(0));
			}

			return rowIds;
		};

		QCOMPARE(findRows(QStringLiteral("АДМИН").toUtf8()), QStringList({RowUuid(1), RowUuid(5)}));
		QCOMPARE(findRows("domain\\admin"), QStringList({RowUuid(2)}));
		QCOMPARE(findRows("OPERATOR"), QStringList({RowUuid(3), RowUuid(6)}));

		// A second start finds the column and the index and fills nothing again
		warnings.clear();
		QVERIFY2(migrate("KeyColumnTestUsers", "LoginKey", "Id"), qPrintable(errorMessage));
		QCOMPARE(warnings.size(), unreadableCount + 1);
		QSqlQuery index = engine.ExecSqlQuery(isSqlite
					? R"(SELECT COUNT(*) FROM sqlite_master WHERE type = 'index' AND name = 'KeyColumnTestUsers_LoginKey')"
					: R"(SELECT COUNT(*) FROM pg_indexes WHERE indexname = 'KeyColumnTestUsers_LoginKey')");
		QVERIFY(index.next());
		QCOMPARE(index.value(0).toInt(), 1);
		index.finish();

		// The engine guards writes that bypass the application validator. Existing
		// duplicates survive the upgrade, and a distinct login can be saved.
		auto writeKey = [&engine](int row, int user, const QString& key, const QString& state){
			return engine.Exec(QStringLiteral(R"(INSERT INTO "KeyColumnTestUsers" VALUES ('%1', '%2', '{}', '%3', '%4'))")
						.arg(RowUuid(row), RowUuid(100 + user), state, key).toUtf8());
		};
		QVERIFY(writeKey(7, 7, QStringLiteral("operator"), QStringLiteral("InActive")));
		QVERIFY(!writeKey(8, 8, QStringLiteral("operator"), QStringLiteral("Active")));
		QVERIFY(!engine.Exec(QStringLiteral(R"(UPDATE "KeyColumnTestUsers" SET "State" = 'Active' WHERE "Id" = '%1')")
						.arg(RowUuid(7)).toUtf8()));
		QVERIFY(writeKey(8, 8, QStringLiteral("independent"), QStringLiteral("Active")));

		// E-mails: filled from the documents, no write guard, and the users without one are no duplicates
		QVERIFY(engine.Exec(QStringLiteral(R"(INSERT INTO "KeyColumnTestUsers" ("Id", "DocumentId", "Document", "State", "LoginKey") VALUES ('%1', '%2', '{"Id": "eve", "Mail": "Eve@Example.com"}', 'Active', 'eve'))")
					.arg(RowUuid(11), RowUuid(111)).toUtf8()));
		warnings.clear();
		QVERIFY2(migrate("KeyColumnTestUsers", "MailKey", "Mail", QString(), false), qPrintable(errorMessage));
		QCOMPARE(warnings.size(), unreadableCount);
		QSqlQuery mailKey = engine.ExecSqlQuery(QStringLiteral(R"(SELECT "MailKey" FROM "KeyColumnTestUsers" WHERE "Id" = '%1')").arg(RowUuid(11)).toUtf8());
		QVERIFY(mailKey.next());
		QCOMPARE(mailKey.value(0).toString(), QStringLiteral("eve@example.com"));
		mailKey.finish();

		auto writeMail = [&engine](int row, const QString& loginKey, const QString& mailKey){
			return engine.Exec(QStringLiteral(R"(INSERT INTO "KeyColumnTestUsers" ("Id", "DocumentId", "Document", "State", "LoginKey", "MailKey") VALUES ('%1', '%1', '{}', 'Active', '%2', '%3'))")
						.arg(RowUuid(row), loginKey, mailKey).toUtf8());
		};
		QVERIFY(writeMail(12, QStringLiteral("carl"), QStringLiteral("team@example.com")));
		QVERIFY(writeMail(13, QStringLiteral("dora"), QStringLiteral("team@example.com")));
		// The guard of the logins still holds
		QVERIFY(!writeMail(14, QStringLiteral("carl"), QStringLiteral("other@example.com")));

		warnings.clear();
		QVERIFY2(migrate("KeyColumnTestUsers", "MailKey", "Mail", QString(), false), qPrintable(errorMessage));
		QCOMPARE(warnings.size(), unreadableCount + 1);

		QVERIFY(engine.Exec(R"(DROP TABLE "KeyColumnTestUsers")"));

		// Check the storage-level product and tenant scopes on both backends.
		QVERIFY(engine.Exec(isSqlite
					? R"(CREATE TABLE "KeyColumnTestRoles" ("Id" TEXT PRIMARY KEY, "DocumentId" TEXT NOT NULL, "Document" TEXT NOT NULL, "State" TEXT))"
					: R"(CREATE TABLE "KeyColumnTestRoles" ("Id" UUID PRIMARY KEY, "DocumentId" UUID NOT NULL, "Document" jsonb NOT NULL, "State" TEXT))"));
		QVERIFY(engine.Exec(R"(CREATE TABLE "KeyColumnTestBindings" ("TenantId" TEXT, "EntityType" TEXT, "EntityId" TEXT))"));
		warnings.clear();
		QVERIFY2(migrate("KeyColumnTestRoles", "RoleIdKey", "RoleId", QStringLiteral("\"KeyColumnTestBindings\"")), qPrintable(errorMessage));

		auto writeRole = [&engine](int id, const QString& tenant, const QString& product){
			if (!tenant.isEmpty() && !engine.Exec(QStringLiteral(R"(INSERT INTO "KeyColumnTestBindings" VALUES ('%1', 'KeyColumnTestRoles', '%2'))")
							.arg(tenant, RowUuid(id)).toUtf8())){
				return false;
			}
			return engine.Exec(QStringLiteral(R"(INSERT INTO "KeyColumnTestRoles" VALUES ('%1', '%1', '{"ProductId":"%2"}', 'Active', 'operator'))")
						.arg(RowUuid(id), product).toUtf8());
		};
		QVERIFY(writeRole(1, QStringLiteral("tenant-a"), QStringLiteral("product-a")));
		QVERIFY(writeRole(2, QStringLiteral("tenant-b"), QStringLiteral("product-a")));
		QVERIFY(writeRole(3, QStringLiteral("tenant-a"), QStringLiteral("product-b")));
		QVERIFY(!writeRole(4, QStringLiteral("tenant-a"), QStringLiteral("product-a")));
		QVERIFY(writeRole(5, QString(), QStringLiteral("product-a")));
		QVERIFY(!writeRole(6, QString(), QStringLiteral("product-a")));
		QVERIFY(engine.Exec(R"(DROP TABLE "KeyColumnTestRoles")"));
		QVERIFY(engine.Exec(R"(DROP TABLE "KeyColumnTestBindings")"));
		if (!isSqlite){
			QVERIFY(engine.Exec(R"(DROP FUNCTION "KeyColumnTestRoles_IdentifierGuard"())"));
			QVERIFY(engine.Exec(R"(DROP TABLE "KeyColumnTestRoles_IdentifierGuard_Lock")"));
			QVERIFY(engine.Exec(R"(DROP FUNCTION "KeyColumnTestUsers_IdentifierGuard"())"));
			QVERIFY(engine.Exec(R"(DROP TABLE "KeyColumnTestUsers_IdentifierGuard_Lock")"));
		}
		database.close();
	}

	QSqlDatabase::removeDatabase(connectionName);
}


I_ADD_TEST(CIdentifierManagementTest);
