// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CIdentifierManagementTest.h"


// Qt includes
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

// ACF includes
#include <ilog/CMessage.h>
#include <iprm/TParamsPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CRole.h>
#include <imtauth/CRoleDocumentValidatorComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/UserIdentifiers.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imtbase/IComplexCollectionFilter.h>


namespace
{


/**
	Users or roles in memory, selected like the SQL collections: FO_EQUAL compares exactly, FO_STARTS_WITH ignores the
	case and treats '%' and '_' as wildcards (LIKE / ILIKE). "Id" is the login of a user, "ProductId" the product of a role.
*/
class CTestCollection: public imtbase::CObjectCollectionBase
{
public:
	bool m_isFilterSupported = true;
	bool m_isSelectionFailing = false;
	QSet<QByteArray> m_unreadableIds;
	int m_loadCount = 0;

	QByteArray AddUser(const QByteArray& objectId, const QByteArray& login)
	{
		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid(objectId);
		user.SetId(login);
		user.SetName(QString::fromUtf8(login));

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
		const_cast<CTestCollection*>(this)->m_loadCount++;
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

		const imtauth::IRole* rolePtr = dynamic_cast<const imtauth::IRole*>(dataPtr.GetPtr());
		if (rolePtr != nullptr && columnId == "ProductId"){
			return QString::fromUtf8(rolePtr->GetProductId());
		}

		if (rolePtr != nullptr && columnId == "RoleId"){
			return QString::fromUtf8(rolePtr->GetRoleId());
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

	// Only the candidates are loaded, not every user
	users.m_loadCount = 0;
	imtauth::UserIdentifiers::FindUsersByLogin(users, "a%b");
	QVERIFY(users.m_loadCount <= 1);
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
}


I_ADD_TEST(CIdentifierManagementTest);


