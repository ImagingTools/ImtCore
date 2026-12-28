// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CLdapUserGroupSynchronizerComp.h>


// Windows includes
#ifdef Q_OS_WIN
#include <windows.h>
#include <sddl.h>
#include <ActiveDS.h>
#include <Adshlp.h>
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "activeds.lib")
#pragma comment(lib, "adsiid.lib")
#endif

// STL includes
#include <algorithm>
#include <utility>

// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QMap>
#include <QtCore/QMutexLocker>
#include <QtCore/QPair>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QUuid>

// ACF includes
#include <istd/CChangeGroup.h>
#include <istd/TInterfacePtr.h>
#include <ilog/CMessageContainer.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtcore/Version.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtauth/CUserGroupFilter.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserInfo.h>


namespace imtauth
{


// First ImtCore version storing the system infos of a user group (see CUserGroupInfo::Serialize).
static const quint32 s_minSystemInfoImtCoreVersion = 23950;


#ifdef Q_OS_WIN
static QByteArray ConvertSidToString(void* sidDataPtr, DWORD sidSize)
{
	if (sidDataPtr == nullptr || sidSize == 0 || !IsValidSid(sidDataPtr) || GetLengthSid(sidDataPtr) > sidSize){
		return QByteArray();
	}

	QByteArray result;

	LPWSTR sidStringPtr = NULL;
	if (ConvertSidToStringSidW(sidDataPtr, &sidStringPtr)){
		result = QString::fromWCharArray(sidStringPtr).toUtf8();
		LocalFree(sidStringPtr);
	}

	return result;
}


/**
	Get the NetBIOS name of the domain of the account with the given SID, empty if it cannot be resolved.
*/
static QString LookupDomainName(void* sidDataPtr)
{
	if (sidDataPtr == nullptr || !IsValidSid(sidDataPtr)){
		return QString();
	}

	DWORD nameSize = 0;
	DWORD domainNameSize = 0;
	SID_NAME_USE sidNameUse;
	LookupAccountSidW(NULL, sidDataPtr, NULL, &nameSize, NULL, &domainNameSize, &sidNameUse);
	if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || nameSize == 0 || domainNameSize == 0){
		return QString();
	}

	std::wstring name(nameSize, L'\0');
	std::wstring domainName(domainNameSize, L'\0');
	if (!LookupAccountSidW(NULL, sidDataPtr, &name[0], &nameSize, &domainName[0], &domainNameSize, &sidNameUse)){
		return QString();
	}

	return QString::fromWCharArray(domainName.c_str(), int(domainNameSize));
}


static HRESULT ReadStringColumn(
			IDirectorySearch& search,
			ADS_SEARCH_HANDLE searchHandle,
			LPWSTR attributeName,
			ADSTYPE valueType,
			QStringList& values)
{
	values.clear();

	ADS_SEARCH_COLUMN column;
	HRESULT retVal = search.GetColumn(searchHandle, attributeName, &column);
	if (FAILED(retVal)){
		return retVal;
	}

	retVal = E_UNEXPECTED;
	if (column.dwADsType == valueType){
		for (DWORD index = 0; index < column.dwNumValues; ++index){
			const ADSVALUE& value = column.pADsValues[index];
			values << QString::fromWCharArray((valueType == ADSTYPE_DN_STRING) ? value.DNString : value.CaseIgnoreString);
		}

		retVal = S_OK;
	}

	search.FreeColumn(&column);

	return retVal;
}


static HRESULT ReadIntegerColumn(
			IDirectorySearch& search,
			ADS_SEARCH_HANDLE searchHandle,
			LPWSTR attributeName,
			DWORD& value)
{
	value = 0;

	ADS_SEARCH_COLUMN column;
	HRESULT retVal = search.GetColumn(searchHandle, attributeName, &column);
	if (FAILED(retVal)){
		return retVal;
	}

	retVal = E_UNEXPECTED;
	if (column.dwADsType == ADSTYPE_INTEGER && column.dwNumValues > 0){
		value = column.pADsValues->Integer;

		retVal = S_OK;
	}

	search.FreeColumn(&column);

	return retVal;
}


/**
	Get the text of an HRESULT for the diagnostic messages: the code, the system message and the extended ADSI (LDAP) error if available.
*/
static QString GetResultText(HRESULT result)
{
	QString text = QStringLiteral("0x%1").arg(quint32(result), 8, 16, QLatin1Char('0'));

	const DWORD messageCode = (HRESULT_FACILITY(result) == FACILITY_WIN32) ? DWORD(HRESULT_CODE(result)) : DWORD(result);

	LPWSTR messagePtr = nullptr;
	const DWORD messageLength = FormatMessageW(
				FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
				NULL,
				messageCode,
				0,
				reinterpret_cast<LPWSTR>(&messagePtr),
				0,
				NULL);
	if (messageLength > 0 && messagePtr != nullptr){
		text += QStringLiteral(" ") + QString::fromWCharArray(messagePtr, int(messageLength)).trimmed();
	}

	if (messagePtr != nullptr){
		LocalFree(messagePtr);
	}

	// The LDAP provider reports the server error (e.g. invalid credentials, referral) only through ADsGetLastError.
	if (result == HRESULT_FROM_WIN32(ERROR_EXTENDED_ERROR)){
		DWORD lastError = 0;
		WCHAR errorText[512] = {0};
		WCHAR providerName[64] = {0};
		if (SUCCEEDED(ADsGetLastError(&lastError, errorText, 512, providerName, 64)) && errorText[0] != 0){
			text += QStringLiteral(" [%1: %2]").arg(QString::fromWCharArray(providerName), QString::fromWCharArray(errorText).trimmed());
		}
	}

	return text;
}


/**
	Open the directory search of the given ADSI path, an empty path is the default naming context.
	The opened path is returned in \c openedPath, the reason of a failure in \c errorText.
*/
static IDirectorySearch* OpenDirectorySearch(const QString& path, QString& openedPath, QString& errorText)
{
	QString searchPath = path;

	HRESULT hr = S_OK;
	if (searchPath.isEmpty()){
		IADs* rootDsePtr = nullptr;
		hr = ADsGetObject(L"LDAP://rootDSE", IID_IADs, (void**)&rootDsePtr);
		if (SUCCEEDED(hr) && rootDsePtr != nullptr){
			BSTR propName = SysAllocString(L"defaultNamingContext");
			VARIANT var;
			VariantInit(&var);
			hr = rootDsePtr->Get(propName, &var);
			SysFreeString(propName);

			if (SUCCEEDED(hr) && var.vt == VT_BSTR){
				searchPath = QStringLiteral("LDAP://%1").arg(QString::fromWCharArray(var.bstrVal));
			}

			VariantClear(&var);
			rootDsePtr->Release();
		}

		if (searchPath.isEmpty()){
			// Typical cause: the server account is not a domain account or no domain controller is reachable.
			errorText = QStringLiteral("Unable to determine the domain of the computer (LDAP://rootDSE, defaultNamingContext): %1. Configure the base DN or check the domain membership of the server account")
						.arg(FAILED(hr) ? GetResultText(hr) : QStringLiteral("no naming context"));

			return nullptr;
		}
	}

	openedPath = searchPath;

	IDirectorySearch* searchPtr = nullptr;
	hr = ADsGetObject(reinterpret_cast<LPCWSTR>(searchPath.utf16()), IID_IDirectorySearch, (void**)&searchPtr);
	if (FAILED(hr) || searchPtr == nullptr){
		errorText = QStringLiteral("Unable to open the directory '%1': %2").arg(searchPath, GetResultText(hr));

		return nullptr;
	}

	return searchPtr;
}
#endif


static void SetErrorText(QString* errorTextPtr, const QString& errorText)
{
	if (errorTextPtr != nullptr){
		*errorTextPtr = errorText;
	}
}


static QString JoinNames(const QStringList& names, int maxCount = 20)
{
	if (names.count() <= maxCount){
		return names.join(QStringLiteral(", "));
	}

	return names.mid(0, maxCount).join(QStringLiteral(", ")) + QStringLiteral(" ... (%1 more)").arg(names.count() - maxCount);
}


typedef CLdapUserGroupSynchronizerComp::LdapUser LdapUser;


typedef QMap<QByteArray, QByteArrayList> ParentGroupsMap;


static bool HasAncestorGroup(const ParentGroupsMap& parentGroupsMap, const QByteArray& groupId, const QByteArray& ancestorGroupId)
{
	QSet<QByteArray> visitedGroupIds;
	QByteArrayList pendingGroupIds = parentGroupsMap.value(groupId);
	while (!pendingGroupIds.isEmpty()){
		const QByteArray currentGroupId = pendingGroupIds.takeLast();
		if (currentGroupId == ancestorGroupId){
			return true;
		}

		if (!visitedGroupIds.contains(currentGroupId)){
			visitedGroupIds.insert(currentGroupId);
			pendingGroupIds << parentGroupsMap.value(currentGroupId);
		}
	}

	return false;
}


static bool IsSystemGroup(const IUserGroupInfo& groupInfo, const QByteArray& systemId)
{
	for (const IUserGroupInfo::SystemInfo& systemInfo : groupInfo.GetSystemInfos()){
		if (systemInfo.systemId == systemId){
			return true;
		}
	}

	return false;
}


static bool IsSystemUser(const IUserInfo& userInfo, const QByteArray& systemId)
{
	for (const IUserInfo::SystemInfo& systemInfo : userInfo.GetSystemInfos()){
		if (systemInfo.systemId == systemId){
			return true;
		}
	}

	return false;
}


/**
	Find a stored user without SID having the login of the LDAP user: the user principal name, the account name or DOMAIN\account name.
	The DOMAIN\account name is matched only with the domain of the LDAP user, a login with another domain is another account.
*/
static QByteArray FindUserIdByLogin(const QMap<QString, QByteArrayList>& userIdsByLogin, const LdapUser& ldapUser)
{
	QStringList logins;
	logins << QString::fromUtf8(ldapUser.login).toLower();
	if (!ldapUser.accountName.isEmpty()){
		logins << QString::fromUtf8(ldapUser.accountName).toLower();
	}
	if (!ldapUser.domainAccountName.isEmpty()){
		logins << QString::fromUtf8(ldapUser.domainAccountName).toLower();
	}

	for (const QString& login : std::as_const(logins)){
		const QByteArrayList userIds = userIdsByLogin.value(login);
		if (!userIds.isEmpty()){
			return userIds.first();
		}
	}

	return QByteArray();
}


static void SortGroupIndexesByName(const CLdapUserGroupSynchronizerComp::LdapGroups& groups, QList<int>& indexes)
{
	std::sort(indexes.begin(), indexes.end(), [&groups](int first, int second){
		int result = groups[first].name.compare(groups[second].name, Qt::CaseInsensitive);
		if (result != 0){
			return result < 0;
		}

		return groups[first].sid < groups[second].sid;
	});
}


static void AddGroupBranch(
			const QMap<int, QList<int>>& childIndexes,
			int index,
			int level,
			QSet<int>& branchIndexes,
			QSet<int>& addedIndexes,
			CLdapUserGroupSynchronizerComp::LdapGroupTree& tree)
{
	CLdapUserGroupSynchronizerComp::LdapGroupTreeItem item;
	item.groupIndex = index;
	item.level = level;
	tree.append(item);

	addedIndexes.insert(index);

	// Cyclic group memberships are shown only once in a branch.
	branchIndexes.insert(index);

	for (int childIndex : childIndexes.value(index)){
		if (!branchIndexes.contains(childIndex)){
			AddGroupBranch(childIndexes, childIndex, level + 1, branchIndexes, addedIndexes, tree);
		}
	}

	branchIndexes.remove(index);
}


// public methods

CLdapUserGroupSynchronizerComp::CLdapUserGroupSynchronizerComp()
	:m_synchronizationThread(*this)
{
}


QByteArray CLdapUserGroupSynchronizerComp::GetGroupObjectId(const QByteArray& sid)
{
	static const QUuid s_namespaceUuid(QStringLiteral("8f3c2a5e-6d41-4b7a-9e0f-2c5d8a1b7e93"));

	return QUuid::createUuidV5(s_namespaceUuid, sid).toByteArray(QUuid::WithoutBraces);
}


QByteArray CLdapUserGroupSynchronizerComp::GetUserObjectId(const QByteArray& sid)
{
	static const QUuid s_namespaceUuid(QStringLiteral("3b6e9d1c-5f27-4a80-b4c3-7e1a9f2d6c58"));

	return QUuid::createUuidV5(s_namespaceUuid, sid).toByteArray(QUuid::WithoutBraces);
}


bool CLdapUserGroupSynchronizerComp::IsMatchingName(const QString& nameFilter, const QString& name)
{
	QStringList filterParts = (nameFilter.isEmpty() ? QStringLiteral("*") : nameFilter).split(QLatin1Char('*'));
	for (QString& filterPart : filterParts){
		filterPart = QRegularExpression::escape(filterPart);
	}

	const QRegularExpression expression(
				QRegularExpression::anchoredPattern(filterParts.join(QStringLiteral(".*"))),
				QRegularExpression::CaseInsensitiveOption);

	return expression.match(name).hasMatch();
}


CLdapUserGroupSynchronizerComp::LdapGroupTree CLdapUserGroupSynchronizerComp::CreateGroupTree(const LdapGroups& groups)
{
	QMap<QByteArray, int> shownIndexes;
	for (int index = 0; index < groups.count(); ++index){
		const LdapGroup& group = groups[index];
		if (group.isMatching && !group.sid.isEmpty() && !shownIndexes.contains(group.sid)){
			shownIndexes[group.sid] = index;
		}
	}

	QMap<int, QList<int>> childIndexes;
	QList<int> rootIndexes;
	for (int index : std::as_const(shownIndexes)){
		QSet<int> parentIndexes;
		for (const QByteArray& parentSid : groups[index].parentSids){
			int parentIndex = shownIndexes.value(parentSid, -1);
			if (parentIndex >= 0 && parentIndex != index && !parentIndexes.contains(parentIndex)){
				parentIndexes.insert(parentIndex);
				childIndexes[parentIndex].append(index);
			}
		}

		if (parentIndexes.isEmpty()){
			rootIndexes.append(index);
		}
	}

	SortGroupIndexesByName(groups, rootIndexes);
	for (QList<int>& indexes : childIndexes){
		SortGroupIndexesByName(groups, indexes);
	}

	LdapGroupTree tree;
	QSet<int> branchIndexes;
	QSet<int> addedIndexes;
	for (int index : std::as_const(rootIndexes)){
		AddGroupBranch(childIndexes, index, 0, branchIndexes, addedIndexes, tree);
	}

	// Groups only reachable through a membership cycle have no root group, they are shown on the top level.
	QList<int> remainingIndexes;
	for (int index : std::as_const(shownIndexes)){
		if (!addedIndexes.contains(index)){
			remainingIndexes.append(index);
		}
	}

	SortGroupIndexesByName(groups, remainingIndexes);
	for (int index : std::as_const(remainingIndexes)){
		if (!addedIndexes.contains(index)){
			AddGroupBranch(childIndexes, index, 0, branchIndexes, addedIndexes, tree);
		}
	}

	return tree;
}


QString CLdapUserGroupSynchronizerComp::GetSearchPath(const QString& baseDn)
{
	static const QString s_ldapScheme = QStringLiteral("LDAP://");

	const QString trimmedBaseDn = baseDn.trimmed();
	if (trimmedBaseDn.isEmpty()){
		return QString();
	}

	if (trimmedBaseDn.startsWith(s_ldapScheme, Qt::CaseInsensitive)){
		// The provider name of an ADSI path is case-sensitive.
		return s_ldapScheme + trimmedBaseDn.mid(s_ldapScheme.size());
	}

	// A slash separates the server from the DN in an ADSI path, inside of the DN it must be escaped.
	QString escapedBaseDn;
	for (int index = 0; index < trimmedBaseDn.size(); ++index){
		const QChar character = trimmedBaseDn.at(index);
		if (character == QLatin1Char('\\') && index + 1 < trimmedBaseDn.size()){
			// Already escaped characters are kept.
			escapedBaseDn += character;
			escapedBaseDn += trimmedBaseDn.at(++index);
		}
		else if (character == QLatin1Char('/')){
			escapedBaseDn += QStringLiteral("\\/");
		}
		else if (character == QLatin1Char(',')){
			escapedBaseDn += character;
			while (index + 1 < trimmedBaseDn.size() && trimmedBaseDn.at(index + 1).isSpace()){
				++index;
			}
		}
		else{
			escapedBaseDn += character;
		}
	}

	return s_ldapScheme + escapedBaseDn;
}


QString CLdapUserGroupSynchronizerComp::GetSearchFilter(const QString& nameFilter, const QByteArrayList& additionalSids)
{
	static const QString s_groupFilter = QStringLiteral("(objectCategory=group)");

	// Special characters are escaped as defined by RFC 4515, consecutive wildcards are not allowed in a substring filter.
	QString nameValue;
	for (const QChar character : nameFilter){
		if (character == QLatin1Char('*')){
			if (!nameValue.endsWith(QLatin1Char('*'))){
				nameValue += character;
			}
		}
		else if (character == QLatin1Char('\\')){
			nameValue += QStringLiteral("\\5c");
		}
		else if (character == QLatin1Char('(')){
			nameValue += QStringLiteral("\\28");
		}
		else if (character == QLatin1Char(')')){
			nameValue += QStringLiteral("\\29");
		}
		else if (character.isNull()){
			nameValue += QStringLiteral("\\00");
		}
		else{
			nameValue += character;
		}
	}

	if (nameValue.isEmpty() || nameValue == QStringLiteral("*")){
		return s_groupFilter;
	}

	// Active Directory accepts the string format of a SID in a filter of objectSid, only valid SIDs are used (no escaping needed).
	static const QRegularExpression s_sidExpression(QStringLiteral("^S-1(-[0-9]+)+$"));

	QStringList sidFilters;
	for (const QByteArray& sid : additionalSids){
		const QString sidString = QString::fromLatin1(sid);
		const QString sidFilter = QStringLiteral("(objectSid=%1)").arg(sidString);
		if (s_sidExpression.match(sidString).hasMatch() && !sidFilters.contains(sidFilter)){
			sidFilters << sidFilter;
		}
	}

	const QString nameFilterPart = QStringLiteral("(name=%1)").arg(nameValue);
	if (sidFilters.isEmpty()){
		return QStringLiteral("(&%1%2)").arg(s_groupFilter, nameFilterPart);
	}

	return QStringLiteral("(&%1(|%2%3))").arg(s_groupFilter, nameFilterPart, sidFilters.join(QString()));
}


QString CLdapUserGroupSynchronizerComp::GetDomainSearchPath(const QString& baseDn)
{
	static const QString s_ldapScheme = QStringLiteral("LDAP://");

	const QString searchPath = GetSearchPath(baseDn);
	if (searchPath.isEmpty()){
		return QString();
	}

	// An escaped slash or comma belongs to the value, an unescaped slash separates the server from the DN.
	const QString path = searchPath.mid(s_ldapScheme.size());
	QString serverPart;
	QString dn = path;
	for (int index = 0; index < path.size(); ++index){
		if (path.at(index) == QLatin1Char('\\')){
			++index;
		}
		else if (path.at(index) == QLatin1Char('/')){
			serverPart = path.left(index + 1);
			dn = path.mid(index + 1);

			break;
		}
	}

	QStringList rdns;
	QString rdn;
	for (int index = 0; index < dn.size(); ++index){
		const QChar character = dn.at(index);
		if (character == QLatin1Char('\\') && index + 1 < dn.size()){
			rdn += character;
			rdn += dn.at(++index);
		}
		else if (character == QLatin1Char(',')){
			rdns << rdn.trimmed();
			rdn.clear();
		}
		else{
			rdn += character;
		}
	}

	rdns << rdn.trimmed();

	QStringList domainRdns;
	for (int index = rdns.size() - 1; index >= 0; --index){
		if (!rdns[index].startsWith(QStringLiteral("DC="), Qt::CaseInsensitive)){
			break;
		}

		domainRdns.prepend(rdns[index]);
	}

	if (domainRdns.isEmpty()){
		return searchPath;
	}

	return s_ldapScheme + serverPart + domainRdns.join(QLatin1Char(','));
}


QStringList CLdapUserGroupSynchronizerComp::GetUserSearchFilters(const QStringList& groupDns, int maxGroupCount)
{
	static const QString s_userFilter = QStringLiteral("(objectCategory=person)(objectClass=user)");

	if (maxGroupCount < 1){
		maxGroupCount = 1;
	}

	QSet<QString> addedDns;
	QStringList memberFilters;
	for (const QString& groupDn : groupDns){
		if (groupDn.isEmpty() || addedDns.contains(groupDn.toLower())){
			continue;
		}

		addedDns.insert(groupDn.toLower());

		// The DN is an assertion value: all special characters of the filter syntax are escaped as defined by RFC 4515.
		QString dnValue;
		for (const QChar character : groupDn){
			if (character == QLatin1Char('\\')){
				dnValue += QStringLiteral("\\5c");
			}
			else if (character == QLatin1Char('*')){
				dnValue += QStringLiteral("\\2a");
			}
			else if (character == QLatin1Char('(')){
				dnValue += QStringLiteral("\\28");
			}
			else if (character == QLatin1Char(')')){
				dnValue += QStringLiteral("\\29");
			}
			else if (character.isNull()){
				dnValue += QStringLiteral("\\00");
			}
			else{
				dnValue += character;
			}
		}

		memberFilters << QStringLiteral("(memberOf=%1)").arg(dnValue);
	}

	QStringList filters;
	for (int index = 0; index < memberFilters.count(); index += maxGroupCount){
		const QStringList batch = memberFilters.mid(index, maxGroupCount);
		const QString memberFilter = (batch.count() == 1) ? batch.first() : QStringLiteral("(|%1)").arg(batch.join(QString()));

		filters << QStringLiteral("(&%1%2)").arg(s_userFilter, memberFilter);
	}

	return filters;
}


bool CLdapUserGroupSynchronizerComp::ReadLdapGroups(
			const QString& nameFilter,
			const QString& baseDn,
			LdapGroups& groups,
			const ReadingProgressFunction& progressFunction,
			const QByteArrayList& additionalSids,
			QString* errorTextPtr)
{
	groups.clear();
	SetErrorText(errorTextPtr, QString());

#ifdef Q_OS_WIN
	HRESULT hrCom = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	bool shouldUninit = SUCCEEDED(hrCom);
	if (!shouldUninit && hrCom != RPC_E_CHANGED_MODE){
		SetErrorText(errorTextPtr, QStringLiteral("Unable to initialize COM: %1").arg(GetResultText(hrCom)));

		return false;
	}

	bool retVal = false;
	QString errorText;

	// Distinguished names are needed to resolve the nesting (memberOf) to SIDs.
	QMap<QString, QByteArray> sidsByDn;
	QMap<QByteArray, QStringList> parentDnsBySid;
	LdapGroups foundGroups;

	QString searchPath;
	IDirectorySearch* searchPtr = OpenDirectorySearch(GetSearchPath(baseDn), searchPath, errorText);
	if (searchPtr != nullptr){
		ADS_SEARCHPREF_INFO searchPreferences[2];
		searchPreferences[0].dwSearchPref = ADS_SEARCHPREF_SEARCH_SCOPE;
		searchPreferences[0].vValue.dwType = ADSTYPE_INTEGER;
		searchPreferences[0].vValue.Integer = ADS_SCOPE_SUBTREE;
		searchPreferences[1].dwSearchPref = ADS_SEARCHPREF_PAGESIZE;
		searchPreferences[1].vValue.dwType = ADSTYPE_INTEGER;
		searchPreferences[1].vValue.Integer = 500;

		// Without paging the result is silently truncated, all preferences must be accepted.
		HRESULT hr = searchPtr->SetSearchPreference(searchPreferences, 2);

		// Only the groups of the name filter are read, not the whole directory. The additional groups (e.g. existing mirrors of groups
		// no longer matching the filter after a rename or a changed filter) are read by SID, they are marked as not matching below.
		const QString filterText = GetSearchFilter(nameFilter, additionalSids);
		std::wstring filter = filterText.toStdWString();

		WCHAR nameAttrName[] = L"name";
		WCHAR descriptionAttrName[] = L"description";
		WCHAR sidAttrName[] = L"objectSid";
		WCHAR dnAttrName[] = L"distinguishedName";
		WCHAR memberOfAttrName[] = L"memberOf";
		LPWSTR searchAttrs[] = {nameAttrName, descriptionAttrName, sidAttrName, dnAttrName, memberOfAttrName};

		ADS_SEARCH_HANDLE searchHandle = nullptr;
		if (hr != S_OK){
			errorText = QStringLiteral("The directory '%1' does not accept the search preferences (subtree scope, paging): %2").arg(searchPath, GetResultText(hr));
		}
		else if (progressFunction && !progressFunction(0)){
			hr = E_ABORT;
			errorText = QStringLiteral("The reading of the groups was cancelled");
		}
		else{
			hr = searchPtr->ExecuteSearch(&filter[0], searchAttrs, 5, &searchHandle);
			if (FAILED(hr)){
				errorText = QStringLiteral("Unable to search the groups in '%1' with the filter '%2': %3").arg(searchPath, filterText, GetResultText(hr));
			}
		}

		if (errorText.isEmpty() && SUCCEEDED(hr)){
			bool areRowsComplete = true;

			HRESULT rowResult = S_OK;
			while ((rowResult = searchPtr->GetNextRow(searchHandle)) == S_OK){
				LdapGroup group;
				QString dn;
				QStringList parentDns;

				ADS_SEARCH_COLUMN column;
				if (SUCCEEDED(searchPtr->GetColumn(searchHandle, sidAttrName, &column))){
					if (column.dwADsType == ADSTYPE_OCTET_STRING && column.dwNumValues > 0){
						group.sid = ConvertSidToString(column.pADsValues->OctetString.lpValue, column.pADsValues->OctetString.dwLength);
					}
					searchPtr->FreeColumn(&column);
				}

				QStringList values;
				if (ReadStringColumn(*searchPtr, searchHandle, nameAttrName, ADSTYPE_CASE_IGNORE_STRING, values) == S_OK && !values.isEmpty()){
					group.name = values.first();
				}

				if (ReadStringColumn(*searchPtr, searchHandle, dnAttrName, ADSTYPE_DN_STRING, values) == S_OK && !values.isEmpty()){
					dn = values.first();
				}

				// A group without description or parent groups has no such column, any other error is an incomplete read.
				HRESULT descriptionResult = ReadStringColumn(*searchPtr, searchHandle, descriptionAttrName, ADSTYPE_CASE_IGNORE_STRING, values);
				if (descriptionResult == S_OK && !values.isEmpty()){
					group.description = values.first();
				}

				HRESULT memberOfResult = ReadStringColumn(*searchPtr, searchHandle, memberOfAttrName, ADSTYPE_DN_STRING, parentDns);

				const bool isDescriptionRead = (descriptionResult == S_OK) || (descriptionResult == E_ADS_COLUMN_NOT_SET);
				const bool isMemberOfRead = (memberOfResult == S_OK) || (memberOfResult == E_ADS_COLUMN_NOT_SET);
				if (group.sid.isEmpty() || group.name.isEmpty() || dn.isEmpty() || !isDescriptionRead || !isMemberOfRead){
					QStringList missingAttributes;
					if (group.sid.isEmpty()){
						missingAttributes << QStringLiteral("objectSid");
					}
					if (group.name.isEmpty()){
						missingAttributes << QStringLiteral("name");
					}
					if (dn.isEmpty()){
						missingAttributes << QStringLiteral("distinguishedName");
					}
					if (!isDescriptionRead){
						missingAttributes << QStringLiteral("description (%1)").arg(GetResultText(descriptionResult));
					}
					if (!isMemberOfRead){
						missingAttributes << QStringLiteral("memberOf (%1)").arg(GetResultText(memberOfResult));
					}

					errorText = QStringLiteral("The group '%1' in '%2' cannot be read completely, unreadable attributes: %3")
								.arg(dn.isEmpty() ? (group.name.isEmpty() ? QString::fromUtf8(group.sid) : group.name) : dn, searchPath, missingAttributes.join(QStringLiteral(", ")));

					areRowsComplete = false;

					break;
				}

				group.isMatching = IsMatchingName(nameFilter, group.name);

				group.dn = dn;

				sidsByDn.insert(dn.toLower(), group.sid);
				parentDnsBySid.insert(group.sid, parentDns);
				foundGroups << group;

				if (progressFunction && !progressFunction(foundGroups.count())){
					errorText = QStringLiteral("The reading of the groups was cancelled");

					areRowsComplete = false;

					break;
				}
			}

			retVal = areRowsComplete && (rowResult == S_ADS_NOMORE_ROWS);
			if (areRowsComplete && !retVal){
				// E.g. a lost connection or an exceeded size limit of the server: the snapshot is incomplete.
				errorText = QStringLiteral("The search of the groups in '%1' was interrupted after %2 groups: %3")
							.arg(searchPath).arg(foundGroups.count()).arg(GetResultText(rowResult));
			}

			searchPtr->CloseSearchHandle(searchHandle);
		}

		searchPtr->Release();
	}

	if (shouldUninit){
		CoUninitialize();
	}

	if (!retVal){
		SetErrorText(errorTextPtr, errorText.isEmpty() ? QStringLiteral("Unknown error while reading the groups") : errorText);

		return false;
	}

	// Parent groups outside of the directory search (e.g. of other domains) are ignored.
	for (LdapGroup& group : foundGroups){
		for (const QString& parentDn : parentDnsBySid.value(group.sid)){
			const QByteArray parentSid = sidsByDn.value(parentDn.toLower());
			if (!parentSid.isEmpty() && !group.parentSids.contains(parentSid)){
				group.parentSids << parentSid;
			}
		}
	}

	groups = foundGroups;

	return true;
#else
	Q_UNUSED(nameFilter)
	Q_UNUSED(baseDn)
	Q_UNUSED(progressFunction)
	Q_UNUSED(additionalSids)

	SetErrorText(errorTextPtr, QStringLiteral("Reading the directory is only supported on Windows"));

	return false;
#endif
}


bool CLdapUserGroupSynchronizerComp::ReadLdapUsers(const QString& baseDn, const LdapGroups& groups, LdapUsers& users, QString* errorTextPtr)
{
	users.clear();
	SetErrorText(errorTextPtr, QString());

	QMap<QString, QByteArray> groupSidsByDn;
	QStringList groupDns;
	for (const LdapGroup& group : groups){
		if (!group.dn.isEmpty()){
			groupSidsByDn.insert(group.dn.toLower(), group.sid);
			groupDns << group.dn;
		}
	}

	if (groupSidsByDn.isEmpty()){
		return true;
	}

#ifdef Q_OS_WIN
	HRESULT hrCom = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	bool shouldUninit = SUCCEEDED(hrCom);
	if (!shouldUninit && hrCom != RPC_E_CHANGED_MODE){
		SetErrorText(errorTextPtr, QStringLiteral("Unable to initialize COM: %1").arg(GetResultText(hrCom)));

		return false;
	}

	bool retVal = false;
	QString errorText;
	LdapUsers foundUsers;

	// The members of the groups can be located anywhere in the domain, not only below the base DN.
	QString searchPath;
	IDirectorySearch* searchPtr = OpenDirectorySearch(GetDomainSearchPath(baseDn), searchPath, errorText);
	if (searchPtr != nullptr){
		ADS_SEARCHPREF_INFO searchPreferences[2];
		searchPreferences[0].dwSearchPref = ADS_SEARCHPREF_SEARCH_SCOPE;
		searchPreferences[0].vValue.dwType = ADSTYPE_INTEGER;
		searchPreferences[0].vValue.Integer = ADS_SCOPE_SUBTREE;
		searchPreferences[1].dwSearchPref = ADS_SEARCHPREF_PAGESIZE;
		searchPreferences[1].vValue.dwType = ADSTYPE_INTEGER;
		searchPreferences[1].vValue.Integer = 500;

		// Without paging the result is silently truncated, all preferences must be accepted.
		HRESULT hr = searchPtr->SetSearchPreference(searchPreferences, 2);

		// Only the members of the read groups are transferred, not all users of the domain.
		const QStringList filters = GetUserSearchFilters(groupDns);

		WCHAR sidAttrName[] = L"objectSid";
		WCHAR accountNameAttrName[] = L"sAMAccountName";
		WCHAR principalNameAttrName[] = L"userPrincipalName";
		WCHAR displayNameAttrName[] = L"displayName";
		WCHAR descriptionAttrName[] = L"description";
		WCHAR mailAttrName[] = L"mail";
		WCHAR memberOfAttrName[] = L"memberOf";
		WCHAR accountControlAttrName[] = L"userAccountControl";
		LPWSTR searchAttrs[] = {
					sidAttrName,
					accountNameAttrName,
					principalNameAttrName,
					displayNameAttrName,
					descriptionAttrName,
					mailAttrName,
					memberOfAttrName,
					accountControlAttrName};

		// All filters must be read completely, a partial result would remove the members of the other groups.
		const bool arePreferencesSet = (hr == S_OK);
		if (!arePreferencesSet){
			errorText = QStringLiteral("The directory '%1' does not accept the search preferences (subtree scope, paging): %2").arg(searchPath, GetResultText(hr));
		}

		QSet<QByteArray> foundUserSids;
		QMap<QByteArray, QString> domainNamesBySid;
		int readFilterCount = 0;
		for (const QString& filterText : filters){
			if (!arePreferencesSet){
				break;
			}

			std::wstring filter = filterText.toStdWString();

			ADS_SEARCH_HANDLE searchHandle = nullptr;
			hr = searchPtr->ExecuteSearch(&filter[0], searchAttrs, 8, &searchHandle);
			if (FAILED(hr)){
				errorText = QStringLiteral("Unable to search the members of the groups in '%1' (filter %2 of %3): %4")
							.arg(searchPath).arg(readFilterCount + 1).arg(filters.count()).arg(GetResultText(hr));

				break;
			}

			bool areRowsComplete = true;

			HRESULT rowResult = S_OK;
			while ((rowResult = searchPtr->GetNextRow(searchHandle)) == S_OK){
				LdapUser user;
				QString domainName;

				ADS_SEARCH_COLUMN column;
				if (SUCCEEDED(searchPtr->GetColumn(searchHandle, sidAttrName, &column))){
					if (column.dwADsType == ADSTYPE_OCTET_STRING && column.dwNumValues > 0){
						void* sidDataPtr = column.pADsValues->OctetString.lpValue;
						user.sid = ConvertSidToString(sidDataPtr, column.pADsValues->OctetString.dwLength);

						// The domain name is resolved once per domain SID (account SID without the relative ID).
						if (!user.sid.isEmpty()){
							const QByteArray domainSid = user.sid.left(user.sid.lastIndexOf('-'));
							if (!domainNamesBySid.contains(domainSid)){
								domainNamesBySid.insert(domainSid, LookupDomainName(sidDataPtr));
							}

							domainName = domainNamesBySid.value(domainSid);
						}
					}
					searchPtr->FreeColumn(&column);
				}

				QStringList values;
				if (ReadStringColumn(*searchPtr, searchHandle, accountNameAttrName, ADSTYPE_CASE_IGNORE_STRING, values) == S_OK && !values.isEmpty()){
					user.accountName = values.first().toUtf8();

					// Without the domain name no DOMAIN\account login is matched.
					if (!domainName.isEmpty()){
						user.domainAccountName = (domainName + QLatin1Char('\\') + values.first()).toUtf8();
					}
				}

				// Optional attributes have no column if they are not set, any other error is an incomplete read.
				QString principalName;
				HRESULT principalNameResult = ReadStringColumn(*searchPtr, searchHandle, principalNameAttrName, ADSTYPE_CASE_IGNORE_STRING, values);
				if (principalNameResult == S_OK && !values.isEmpty()){
					principalName = values.first();
				}

				HRESULT displayNameResult = ReadStringColumn(*searchPtr, searchHandle, displayNameAttrName, ADSTYPE_CASE_IGNORE_STRING, values);
				if (displayNameResult == S_OK && !values.isEmpty()){
					user.name = values.first();
				}

				HRESULT descriptionResult = ReadStringColumn(*searchPtr, searchHandle, descriptionAttrName, ADSTYPE_CASE_IGNORE_STRING, values);
				if (descriptionResult == S_OK && !values.isEmpty()){
					user.description = values.first();
				}

				HRESULT mailResult = ReadStringColumn(*searchPtr, searchHandle, mailAttrName, ADSTYPE_CASE_IGNORE_STRING, values);
				if (mailResult == S_OK && !values.isEmpty()){
					user.mail = values.first();
				}

				QStringList memberOfDns;
				HRESULT memberOfResult = ReadStringColumn(*searchPtr, searchHandle, memberOfAttrName, ADSTYPE_DN_STRING, memberOfDns);

				DWORD accountControl = 0;
				HRESULT accountControlResult = ReadIntegerColumn(*searchPtr, searchHandle, accountControlAttrName, accountControl);

				const auto isRead = [](HRESULT result){
					return (result == S_OK) || (result == E_ADS_COLUMN_NOT_SET);
				};

				if (		user.sid.isEmpty() ||
							user.accountName.isEmpty() ||
							!isRead(principalNameResult) ||
							!isRead(displayNameResult) ||
							!isRead(descriptionResult) ||
							!isRead(mailResult) ||
							!isRead(memberOfResult) ||
							!isRead(accountControlResult)){
					QStringList missingAttributes;
					if (user.sid.isEmpty()){
						missingAttributes << QStringLiteral("objectSid");
					}
					if (user.accountName.isEmpty()){
						missingAttributes << QStringLiteral("sAMAccountName");
					}

					const QList<QPair<QString, HRESULT>> optionalResults = {
								{QStringLiteral("userPrincipalName"), principalNameResult},
								{QStringLiteral("displayName"), displayNameResult},
								{QStringLiteral("description"), descriptionResult},
								{QStringLiteral("mail"), mailResult},
								{QStringLiteral("memberOf"), memberOfResult},
								{QStringLiteral("userAccountControl"), accountControlResult}};
					for (const QPair<QString, HRESULT>& optionalResult : optionalResults){
						if (!isRead(optionalResult.second)){
							missingAttributes << QStringLiteral("%1 (%2)").arg(optionalResult.first, GetResultText(optionalResult.second));
						}
					}

					// The user is identified by the SID only, the log must not contain personal data.
					errorText = QStringLiteral("The user '%1' in '%2' cannot be read completely, unreadable attributes: %3")
								.arg(user.sid.isEmpty() ? QStringLiteral("<without SID>") : QString::fromUtf8(user.sid), searchPath, missingAttributes.join(QStringLiteral(", ")));

					areRowsComplete = false;

					break;
				}

				// Disabled accounts cannot log in, they are not members of the mirrored groups.
				if ((accountControl & ADS_UF_ACCOUNTDISABLE) != 0){
					continue;
				}

				// Memberships in groups outside of the read groups (e.g. of other domains) are ignored.
				for (const QString& groupDn : std::as_const(memberOfDns)){
					const QByteArray groupSid = groupSidsByDn.value(groupDn.toLower());
					if (!groupSid.isEmpty() && !user.groupSids.contains(groupSid)){
						user.groupSids << groupSid;
					}
				}

				// A member of several groups can be found by several filters, the memberships are complete in each result.
				if (user.groupSids.isEmpty() || foundUserSids.contains(user.sid)){
					continue;
				}

				foundUserSids.insert(user.sid);

				user.login = principalName.isEmpty() ? user.accountName : principalName.toUtf8();

				foundUsers << user;
			}

			const bool isFilterRead = areRowsComplete && (rowResult == S_ADS_NOMORE_ROWS);
			if (areRowsComplete && !isFilterRead){
				errorText = QStringLiteral("The search of the group members in '%1' (filter %2 of %3) was interrupted: %4")
							.arg(searchPath).arg(readFilterCount + 1).arg(filters.count()).arg(GetResultText(rowResult));
			}

			searchPtr->CloseSearchHandle(searchHandle);

			if (!isFilterRead){
				break;
			}

			++readFilterCount;
		}

		retVal = !filters.isEmpty() && (readFilterCount == filters.count());

		searchPtr->Release();
	}

	if (shouldUninit){
		CoUninitialize();
	}

	if (!retVal){
		SetErrorText(errorTextPtr, errorText.isEmpty() ? QStringLiteral("Unknown error while reading the users") : errorText);

		return false;
	}

	users = foundUsers;

	return true;
#else
	Q_UNUSED(baseDn)

	SetErrorText(errorTextPtr, QStringLiteral("Reading the directory is only supported on Windows"));

	return false;
#endif
}


bool CLdapUserGroupSynchronizerComp::GetMirroredLdapGroups(const LdapGroups& ldapGroups, LdapGroups& mirroredGroups) const
{
	mirroredGroups.clear();

	if (!m_userGroupCollectionCompPtr.IsValid()){
		return false;
	}

	ilog::CMessageContainer readMessages;
	const imtbase::ICollectionInfo::Ids storedGroupIds = m_userGroupCollectionCompPtr->GetElementIds(0, -1, nullptr, &readMessages);
	if (readMessages.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		return false;
	}

	QSet<QByteArray> storedGroupIdSet;
	for (const QByteArray& groupId : storedGroupIds){
		storedGroupIdSet.insert(groupId);
	}

	for (const LdapGroup& ldapGroup : ldapGroups){
		if (ldapGroup.isMatching || storedGroupIdSet.contains(GetGroupObjectId(ldapGroup.sid))){
			mirroredGroups << ldapGroup;
		}
	}

	return true;
}


bool CLdapUserGroupSynchronizerComp::GetStoredLdapGroupSids(QByteArrayList& sids) const
{
	sids.clear();

	if (!m_userGroupCollectionCompPtr.IsValid()){
		return false;
	}

	const QByteArray ldapSystemId = m_ldapSystemIdAttrPtr.IsValid() ? *m_ldapSystemIdAttrPtr : QByteArrayLiteral("Ldap");

	ilog::CMessageContainer readMessages;
	const imtbase::ICollectionInfo::Ids storedGroupIds = m_userGroupCollectionCompPtr->GetElementIds(0, -1, nullptr, &readMessages);
	if (readMessages.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		return false;
	}

	for (const QByteArray& groupId : storedGroupIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IUserGroupInfo* groupInfoPtr = nullptr;
		if (m_userGroupCollectionCompPtr->GetObjectData(groupId, dataPtr)){
			groupInfoPtr = dynamic_cast<const IUserGroupInfo*>(dataPtr.GetPtr());
		}

		if (groupInfoPtr == nullptr){
			return false;
		}

		if (!IsSystemGroup(*groupInfoPtr, ldapSystemId)){
			continue;
		}

		// The ID of a mirror is derived from the SID: a mirror without matching SID was stored by an older version.
		const QByteArray sid = groupInfoPtr->GetSid();
		if (sid.isEmpty() || GetGroupObjectId(sid) != groupId){
			return false;
		}

		sids << sid;
	}

	return true;
}


bool CLdapUserGroupSynchronizerComp::ReadSynchronizedLdapGroups(LdapGroups& groups, QString* errorTextPtr) const
{
	static const QString s_messageSource = QStringLiteral("LDAP group synchronization");

	const QString nameFilter = GetGroupNameFilter();
	const QString baseDn = GetBaseDn();

	QByteArrayList storedSids;
	if (GetStoredLdapGroupSids(storedSids)){
		SendVerboseMessage(
					QStringLiteral("Reading the LDAP groups below '%1' matching '%2' and %3 existing mirrors")
								.arg(baseDn.isEmpty() ? QStringLiteral("<domain of the computer>") : baseDn, nameFilter)
								.arg(storedSids.count()),
					s_messageSource);

		return ReadLdapGroups(nameFilter, baseDn, groups, ReadingProgressFunction(), storedSids, errorTextPtr);
	}

	// Mirrors without SID (stored by an older version) are only found in a snapshot of all groups.
	SendVerboseMessage(
				QStringLiteral("The stored LDAP groups cannot be read or a mirror has no SID yet, all groups below '%1' are read")
							.arg(baseDn.isEmpty() ? QStringLiteral("<domain of the computer>") : baseDn),
				s_messageSource);

	if (!ReadLdapGroups(QStringLiteral("*"), baseDn, groups, ReadingProgressFunction(), QByteArrayList(), errorTextPtr)){
		return false;
	}

	for (LdapGroup& group : groups){
		group.isMatching = IsMatchingName(nameFilter, group.name);
	}

	return true;
}


bool CLdapUserGroupSynchronizerComp::SynchronizeGroups(const LdapGroups& ldapGroups, const LdapUsers* ldapUsersPtr)
{
	static const QString s_messageSource = QStringLiteral("LDAP group synchronization");

	if (!m_userGroupCollectionCompPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("Invalid component configuration: user group collection missing"), s_messageSource);

		return false;
	}

	// An empty system ID is the internal system: the mirrored groups would become internal groups.
	const QByteArray ldapSystemId = m_ldapSystemIdAttrPtr.IsValid() ? *m_ldapSystemIdAttrPtr : QByteArrayLiteral("Ldap");
	if (ldapSystemId.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Invalid component configuration: LDAP system ID is empty"), s_messageSource);

		return false;
	}

	IUserGroupInfo::SystemInfo ldapSystemInfo;
	ldapSystemInfo.systemId = ldapSystemId;
	ldapSystemInfo.systemName = m_ldapSystemNameAttrPtr.IsValid() ? *m_ldapSystemNameAttrPtr : QStringLiteral("LDAP");

	QMap<QByteArray, QString> ldapGroupNamesBySid;
	for (const LdapGroup& ldapGroup : ldapGroups){
		if (ldapGroup.sid.isEmpty() || ldapGroup.name.isEmpty() || ldapGroupNamesBySid.contains(ldapGroup.sid)){
			SendErrorMessage(0, QStringLiteral("Incomplete LDAP group snapshot, the groups are not synchronized"), s_messageSource);

			return false;
		}

		ldapGroupNamesBySid.insert(ldapGroup.sid, ldapGroup.name);
	}

	if (ldapUsersPtr != nullptr){
		if (!m_userCollectionCompPtr.IsValid()){
			SendErrorMessage(0, QStringLiteral("Invalid component configuration: user collection missing"), s_messageSource);

			return false;
		}

		QSet<QByteArray> ldapUserSids;
		for (const LdapUser& ldapUser : *ldapUsersPtr){
			if (ldapUser.sid.isEmpty() || ldapUser.login.isEmpty() || ldapUserSids.contains(ldapUser.sid)){
				SendErrorMessage(0, QStringLiteral("Incomplete LDAP user snapshot, the groups are not synchronized"), s_messageSource);

				return false;
			}

			ldapUserSids.insert(ldapUser.sid);
		}
	}

	imtbase::IObjectCollection& groupCollection = *m_userGroupCollectionCompPtr;
	imtbase::IObjectCollection* userCollectionPtr = (ldapUsersPtr != nullptr) ? m_userCollectionCompPtr.GetPtr() : nullptr;

	// Group changes of other clients are not overwritten between the read and the write of the groups.
	QMutexLocker locker(&CUserGroupInfo::GetUpdateMutex());

	// Groups are only changed after all stored groups were read, an unread LDAP group would be duplicated or not removed.
	ilog::CMessageContainer readMessages;
	const imtbase::ICollectionInfo::Ids storedGroupIds = groupCollection.GetElementIds(0, -1, nullptr, &readMessages);
	if (readMessages.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		SendErrorMessage(0, QStringLiteral("Unable to read the user groups, the groups are not synchronized"), s_messageSource);

		return false;
	}

	QMap<QByteArray, imtbase::IObjectCollection::DataPtr> storedDataPtrs;
	QSet<QByteArray> storedLdapGroupIds;
	for (const QByteArray& groupId : storedGroupIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IUserGroupInfo* groupInfoPtr = nullptr;
		if (groupCollection.GetObjectData(groupId, dataPtr)){
			groupInfoPtr = dynamic_cast<const IUserGroupInfo*>(dataPtr.GetPtr());
		}

		if (groupInfoPtr == nullptr){
			SendErrorMessage(0, QStringLiteral("Unable to read the user group '%1', the groups are not synchronized").arg(QString::fromUtf8(groupId)), s_messageSource);

			return false;
		}

		storedDataPtrs.insert(groupId, dataPtr);

		if (IsSystemGroup(*groupInfoPtr, ldapSystemId)){
			storedLdapGroupIds.insert(groupId);
		}
	}

	// The groups mirrored by this synchronization: groups of the filter and the existing mirrors of directory groups.
	QMap<QByteArray, QByteArray> objectIdsBySid;
	QSet<QByteArray> mirroredGroupIds;
	QList<const LdapGroup*> mirroredLdapGroups;
	for (const LdapGroup& ldapGroup : ldapGroups){
		const QByteArray groupId = GetGroupObjectId(ldapGroup.sid);

		// A mirror stored without the system flag (e.g. a repository without version information) must not become a duplicate.
		if (storedDataPtrs.contains(groupId) && !storedLdapGroupIds.contains(groupId)){
			SendErrorMessage(
						0,
						QStringLiteral("The user group '%1' mirrors the LDAP group '%2' but is not stored as an LDAP group. Check that the version information is connected to the user group repository").arg(QString::fromUtf8(groupId), ldapGroup.name),
						s_messageSource);

			return false;
		}

		if (ldapGroup.isMatching || storedLdapGroupIds.contains(groupId)){
			objectIdsBySid.insert(ldapGroup.sid, groupId);
			mirroredGroupIds.insert(groupId);
			mirroredLdapGroups << &ldapGroup;
		}
	}

	imtbase::ICollectionInfo::Ids removedGroupIds;
	for (const QByteArray& groupId : storedGroupIds){
		if (storedLdapGroupIds.contains(groupId) && !mirroredGroupIds.contains(groupId)){
			removedGroupIds << groupId;
		}
	}

	// The members of the mirrored groups: existing users are only added to the groups, unknown users are created.
	struct UserChange
	{
		QByteArray userId;
		QString name;
		QString description;
		bool isNew = false;
		imtbase::IObjectCollection::DataPtr userPtr;

		// Changes of an existing user, applied to the current state of the user when it is written.
		QByteArray sid;
		QByteArrayList removedGroupIds;
		QByteArrayList addedGroupIds;
	};

	QList<UserChange> userChanges;
	QSet<QByteArray> managedUserIds;
	QMap<QByteArray, QByteArrayList> memberUserIdsMap;
	if (userCollectionPtr != nullptr){
		ilog::CMessageContainer userReadMessages;
		const imtbase::ICollectionInfo::Ids storedUserIds = userCollectionPtr->GetElementIds(0, -1, nullptr, &userReadMessages);
		if (userReadMessages.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
			SendErrorMessage(0, QStringLiteral("Unable to read the users, the groups are not synchronized"), s_messageSource);

			return false;
		}

		QMap<QByteArray, imtbase::IObjectCollection::DataPtr> storedUserDataPtrs;
		QMap<QByteArray, QByteArray> storedUserIdsBySid;
		QMap<QString, QByteArrayList> storedUserIdsByLogin;
		QSet<QString> storedLogins;
		for (const QByteArray& userId : storedUserIds){
			imtbase::IObjectCollection::DataPtr dataPtr;
			const IUserInfo* userInfoPtr = nullptr;
			if (userCollectionPtr->GetObjectData(userId, dataPtr)){
				userInfoPtr = dynamic_cast<const IUserInfo*>(dataPtr.GetPtr());
			}

			if (userInfoPtr == nullptr){
				SendErrorMessage(0, QStringLiteral("Unable to read the user '%1', the groups are not synchronized").arg(QString::fromUtf8(userId)), s_messageSource);

				return false;
			}

			storedUserDataPtrs.insert(userId, dataPtr);

			const QString login = QString::fromUtf8(userInfoPtr->GetId()).toLower();
			storedLogins.insert(login);

			// Directory accounts (users with SID or created by LDAP) follow the membership of the directory.
			const QByteArray sid = userInfoPtr->GetSid();
			if (!sid.isEmpty()){
				storedUserIdsBySid.insert(sid, userId);
				managedUserIds.insert(userId);
			}
			else{
				storedUserIdsByLogin[login] << userId;
			}

			if (IsSystemUser(*userInfoPtr, ldapSystemId)){
				managedUserIds.insert(userId);
			}
		}

		QMap<QByteArray, QByteArrayList> userGroupIdsMap;
		QMap<QByteArray, QByteArray> ldapSidsByUserId;
		QSet<QByteArray> newUserIds;
		for (const LdapUser& ldapUser : *ldapUsersPtr){
			QByteArrayList groupIds;
			for (const QByteArray& groupSid : ldapUser.groupSids){
				const QByteArray groupId = objectIdsBySid.value(groupSid);
				if (!groupId.isEmpty() && !groupIds.contains(groupId)){
					groupIds << groupId;
				}
			}

			if (groupIds.isEmpty()){
				continue;
			}

			QByteArray userId = storedUserIdsBySid.value(ldapUser.sid);
			if (userId.isEmpty()){
				userId = FindUserIdByLogin(storedUserIdsByLogin, ldapUser);
			}

			if (userId.isEmpty()){
				userId = GetUserObjectId(ldapUser.sid);

				// The login is unique, a user with the same login and another SID is another account.
				if (storedUserDataPtrs.contains(userId) || storedLogins.contains(QString::fromUtf8(ldapUser.login).toLower())){
					SendWarningMessage(
								0,
								QStringLiteral("The LDAP user '%1' cannot be added, the login is already used by another user").arg(QString::fromUtf8(ldapUser.login)),
								s_messageSource);

					continue;
				}

				const QString name = ldapUser.name.isEmpty() ? QString::fromUtf8(ldapUser.accountName) : ldapUser.name;

				CIdentifiableUserInfo* userInfoPtr = new CIdentifiableUserInfo;
				userInfoPtr->SetObjectUuid(userId);
				userInfoPtr->SetId(ldapUser.login);
				userInfoPtr->SetName(name);
				userInfoPtr->SetDescription(ldapUser.description);
				userInfoPtr->SetMail(ldapUser.mail);
				userInfoPtr->SetSid(ldapUser.sid);
				userInfoPtr->AddToSystem(ldapSystemInfo);
				for (const QByteArray& groupId : groupIds){
					userInfoPtr->AddToGroup(groupId);
				}

				UserChange userChange;
				userChange.userId = userId;
				userChange.name = name;
				userChange.description = ldapUser.description;
				userChange.isNew = true;
				userChange.userPtr = imtbase::IObjectCollection::DataPtr::CreateFromUnique(istd::IChangeableUniquePtr(userInfoPtr));

				userChanges << userChange;
				newUserIds.insert(userId);
				storedLogins.insert(QString::fromUtf8(ldapUser.login).toLower());
			}
			else if (ldapSidsByUserId.contains(userId)){
				SendWarningMessage(
							0,
							QStringLiteral("The LDAP user '%1' is ignored, the user '%2' already belongs to another LDAP user").arg(QString::fromUtf8(ldapUser.login), QString::fromUtf8(userId)),
							s_messageSource);

				continue;
			}

			ldapSidsByUserId.insert(userId, ldapUser.sid);
			managedUserIds.insert(userId);
			userGroupIdsMap.insert(userId, groupIds);
			for (const QByteArray& groupId : groupIds){
				memberUserIdsMap[groupId] << userId;
			}
		}

		// Existing users only get the changed memberships, the other user data is managed by the user administration.
		for (const QByteArray& userId : storedUserIds){
			if (!managedUserIds.contains(userId)){
				continue;
			}

			const QByteArrayList desiredGroupIds = userGroupIdsMap.value(userId);
			const IUserInfo* storedUserInfoPtr = dynamic_cast<const IUserInfo*>(storedUserDataPtrs.value(userId).GetPtr());
			Q_ASSERT(storedUserInfoPtr != nullptr);

			UserChange userChange;
			userChange.userId = userId;
			userChange.name = storedUserInfoPtr->GetName();

			// A user found by the login is linked to the directory account, it follows the directory also when it leaves all mirrored groups.
			if (storedUserInfoPtr->GetSid().isEmpty() && ldapSidsByUserId.contains(userId)){
				userChange.sid = ldapSidsByUserId.value(userId);
			}

			const QByteArrayList storedGroupIdsOfUser = storedUserInfoPtr->GetGroups();
			for (const QByteArray& groupId : storedGroupIdsOfUser){
				if (storedLdapGroupIds.contains(groupId) && !desiredGroupIds.contains(groupId)){
					userChange.removedGroupIds << groupId;
				}
			}

			for (const QByteArray& groupId : desiredGroupIds){
				if (!storedGroupIdsOfUser.contains(groupId)){
					userChange.addedGroupIds << groupId;
				}
			}

			if (userChange.sid.isEmpty() && userChange.removedGroupIds.isEmpty() && userChange.addedGroupIds.isEmpty()){
				continue;
			}

			userChanges << userChange;
		}
	}

	// The hierarchy after the synchronization without the parent groups managed by LDAP.
	ParentGroupsMap parentGroupsMap;
	QSet<QString> otherGroupNames;
	for (const QByteArray& groupId : storedGroupIds){
		if (removedGroupIds.contains(groupId)){
			continue;
		}

		const IUserGroupInfo* groupInfoPtr = dynamic_cast<const IUserGroupInfo*>(storedDataPtrs.value(groupId).GetPtr());
		Q_ASSERT(groupInfoPtr != nullptr);

		const bool isMirrored = mirroredGroupIds.contains(groupId);
		if (!isMirrored){
			otherGroupNames.insert(groupInfoPtr->GetName());
		}

		QByteArrayList& parentGroupIds = parentGroupsMap[groupId];
		for (const QByteArray& parentGroupId : groupInfoPtr->GetParentGroups()){
			if (!removedGroupIds.contains(parentGroupId) && (!isMirrored || !storedLdapGroupIds.contains(parentGroupId))){
				parentGroupIds << parentGroupId;
			}
		}
	}

	// LDAP parent groups closing a cycle are omitted, existing links are preferred to keep the result stable.
	QMap<QByteArray, QByteArrayList> ldapParentGroupIdsMap;
	for (int pass = 0; pass < 2; ++pass){
		for (const LdapGroup* ldapGroupPtr : mirroredLdapGroups){
			const QByteArray groupId = objectIdsBySid.value(ldapGroupPtr->sid);

			const IUserGroupInfo* storedGroupInfoPtr = dynamic_cast<const IUserGroupInfo*>(storedDataPtrs.value(groupId).GetPtr());
			const QByteArrayList storedParentGroupIds = (storedGroupInfoPtr != nullptr) ? storedGroupInfoPtr->GetParentGroups() : QByteArrayList();

			QByteArrayList& ldapParentGroupIds = ldapParentGroupIdsMap[groupId];
			for (const QByteArray& parentSid : ldapGroupPtr->parentSids){
				const QByteArray parentGroupId = objectIdsBySid.value(parentSid);
				if (parentGroupId.isEmpty() || parentGroupId == groupId || ldapParentGroupIds.contains(parentGroupId)){
					continue;
				}

				if (storedParentGroupIds.contains(parentGroupId) != (pass == 0)){
					continue;
				}

				if (HasAncestorGroup(parentGroupsMap, parentGroupId, groupId)){
					SendWarningMessage(
								0,
								QStringLiteral("The nesting of the LDAP group '%1' into the group '%2' is ignored, it would create a cycle").arg(ldapGroupPtr->name, ldapGroupNamesBySid.value(parentSid)),
								s_messageSource);

					continue;
				}

				ldapParentGroupIds << parentGroupId;
				parentGroupsMap[groupId] << parentGroupId;
			}
		}
	}

	// Group names are unique: a name used by another group or by several LDAP groups gets the SID.
	QMap<QString, int> ldapNameCounts;
	for (const LdapGroup* ldapGroupPtr : mirroredLdapGroups){
		++ldapNameCounts[ldapGroupPtr->name];
	}

	QMap<QByteArray, QString> groupNames;
	QSet<QString> usedGroupNames = otherGroupNames;
	for (const LdapGroup* ldapGroupPtr : mirroredLdapGroups){
		QString groupName = ldapGroupPtr->name;
		if (otherGroupNames.contains(groupName) || ldapNameCounts.value(groupName) > 1){
			groupName = QStringLiteral("%1 (%2)").arg(ldapGroupPtr->name, QString::fromUtf8(ldapGroupPtr->sid));
		}

		if (usedGroupNames.contains(groupName)){
			SendErrorMessage(0, QStringLiteral("The name of the LDAP group '%1' is already used, the groups are not synchronized").arg(groupName), s_messageSource);

			return false;
		}

		usedGroupNames.insert(groupName);
		groupNames.insert(ldapGroupPtr->sid, groupName);
	}

	// All changes are prepared before the first write.
	struct GroupChange
	{
		QByteArray groupId;
		QString name;
		QString description;
		bool isNew = false;
		imtbase::IObjectCollection::DataPtr groupPtr;
	};

	QList<GroupChange> groupChanges;
	for (const LdapGroup* ldapGroupPtr : mirroredLdapGroups){
		GroupChange groupChange;
		groupChange.groupId = objectIdsBySid.value(ldapGroupPtr->sid);
		groupChange.name = groupNames.value(ldapGroupPtr->sid);
		groupChange.description = ldapGroupPtr->description;

		const QByteArrayList ldapParentGroupIds = ldapParentGroupIdsMap.value(groupChange.groupId);

		if (!storedDataPtrs.contains(groupChange.groupId)){
			CIdentifiableUserGroupInfo* groupInfoPtr = new CIdentifiableUserGroupInfo;
			groupChange.groupPtr = imtbase::IObjectCollection::DataPtr::CreateFromUnique(istd::IChangeableUniquePtr(groupInfoPtr));
			groupChange.isNew = true;

			groupInfoPtr->SetObjectUuid(groupChange.groupId);
			groupInfoPtr->SetId(groupChange.groupId);
			groupInfoPtr->SetName(groupChange.name);
			groupInfoPtr->SetDescription(groupChange.description);
			groupInfoPtr->SetSid(ldapGroupPtr->sid);
			groupInfoPtr->AddToSystem(ldapSystemInfo);
			for (const QByteArray& parentGroupId : ldapParentGroupIds){
				groupInfoPtr->AddParentGroup(parentGroupId);
			}

			if (userCollectionPtr != nullptr){
				groupInfoPtr->SetUsers(memberUserIdsMap.value(groupChange.groupId));
			}

			groupChanges << groupChange;

			continue;
		}

		groupChange.groupPtr = imtbase::IObjectCollection::DataPtr::CreateFromUnique(storedDataPtrs.value(groupChange.groupId)->CloneMe());
		IUserGroupInfo* groupInfoPtr = dynamic_cast<IUserGroupInfo*>(groupChange.groupPtr.GetPtr());
		if (groupInfoPtr == nullptr){
			SendErrorMessage(0, QStringLiteral("Unable to copy the user group '%1', the groups are not synchronized").arg(QString::fromUtf8(groupChange.groupId)), s_messageSource);

			return false;
		}

		bool isChanged = false;

		if (groupInfoPtr->GetName() != groupChange.name){
			groupInfoPtr->SetName(groupChange.name);
			isChanged = true;
		}

		if (groupInfoPtr->GetDescription() != groupChange.description){
			groupInfoPtr->SetDescription(groupChange.description);
			isChanged = true;
		}

		// The SID of the mirror is used to read it in addition to the groups of the name filter (see GetStoredLdapGroupSids).
		if (groupInfoPtr->GetSid() != ldapGroupPtr->sid){
			groupInfoPtr->SetSid(ldapGroupPtr->sid);
			isChanged = true;
		}

		// Parent groups from LDAP follow the directory, internal parent groups assigned by an administrator are kept.
		for (const QByteArray& parentGroupId : groupInfoPtr->GetParentGroups()){
			if (storedLdapGroupIds.contains(parentGroupId) && !ldapParentGroupIds.contains(parentGroupId)){
				groupInfoPtr->RemoveParentGroup(parentGroupId);
				isChanged = true;
			}
		}

		for (const QByteArray& parentGroupId : ldapParentGroupIds){
			if (groupInfoPtr->AddParentGroup(parentGroupId)){
				isChanged = true;
			}
		}

		// Members from LDAP follow the directory, other members assigned by an administrator are kept.
		if (userCollectionPtr != nullptr){
			const QByteArrayList memberUserIds = memberUserIdsMap.value(groupChange.groupId);
			const QSet<QByteArray> memberUserIdSet(memberUserIds.cbegin(), memberUserIds.cend());
			const IUserGroupInfo::UserIds storedUserIds = CUserGroupInfo::GetOwnUsers(*groupInfoPtr);

			IUserGroupInfo::UserIds userIds;
			QSet<QByteArray> keptUserIds;
			for (const QByteArray& userId : storedUserIds){
				if (!managedUserIds.contains(userId) || memberUserIdSet.contains(userId)){
					userIds << userId;
					keptUserIds.insert(userId);
				}
			}

			for (const QByteArray& userId : memberUserIds){
				if (!keptUserIds.contains(userId)){
					userIds << userId;
					keptUserIds.insert(userId);
				}
			}

			if (userIds != storedUserIds){
				groupInfoPtr->SetUsers(userIds);
				isChanged = true;
			}
		}

		if (isChanged){
			groupChanges << groupChange;
		}
	}

	if (groupChanges.isEmpty() && removedGroupIds.isEmpty() && userChanges.isEmpty()){
		SendVerboseMessage(
					QStringLiteral("The user groups are up to date: %1 mirrored LDAP groups, %2 LDAP users%3")
								.arg(mirroredLdapGroups.count())
								.arg(ldapUsersPtr != nullptr ? QString::number(ldapUsersPtr->count()) : QStringLiteral("not synchronized"))
								.arg(ldapUsersPtr != nullptr ? QString() : QStringLiteral(" (members unchanged)")),
					s_messageSource);

		return true;
	}

	// Summary of the prepared changes, written to the log after the changes are stored.
	QStringList createdGroupNames;
	QStringList updatedGroupNames;
	for (const GroupChange& groupChange : groupChanges){
		(groupChange.isNew ? createdGroupNames : updatedGroupNames) << groupChange.name;
	}

	QStringList removedGroupNames;
	for (const QByteArray& groupId : removedGroupIds){
		const IUserGroupInfo* groupInfoPtr = dynamic_cast<const IUserGroupInfo*>(storedDataPtrs.value(groupId).GetPtr());
		removedGroupNames << ((groupInfoPtr != nullptr) ? groupInfoPtr->GetName() : QString::fromUtf8(groupId));
	}

	// The users are identified by their internal ID, the log must not contain personal data.
	QStringList createdUserNames;
	QStringList updatedUserNames;
	for (const UserChange& userChange : userChanges){
		if (userChange.isNew){
			createdUserNames << QString::fromUtf8(userChange.userId);
		}
		else{
			updatedUserNames << QStringLiteral("%1 (+%2/-%3 groups%4)")
						.arg(QString::fromUtf8(userChange.userId))
						.arg(userChange.addedGroupIds.count())
						.arg(userChange.removedGroupIds.count())
						.arg(userChange.sid.isEmpty() ? QString() : QStringLiteral(", linked to the directory account"));
		}
	}

	const bool isTransactionUsed = m_transactionManagerCompPtr.IsValid();
	if (isTransactionUsed && !m_transactionManagerCompPtr->StartTransaction()){
		SendErrorMessage(0, QStringLiteral("Unable to start the transaction, the groups are not synchronized"), s_messageSource);

		return false;
	}

	bool retVal = true;

	{
		istd::CChangeGroup changeGroup(&groupCollection);
		istd::CChangeGroup userChangeGroup(m_userCollectionCompPtr.IsValid() ? m_userCollectionCompPtr.GetPtr() : nullptr);

		// The groups are only removed after all other changes were written.
		for (const GroupChange& groupChange : groupChanges){
			if (groupChange.isNew){
				retVal = !groupCollection.InsertNewObject("Group", groupChange.name, groupChange.description, groupChange.groupPtr.GetPtr(), groupChange.groupId).isEmpty();
			}
			else{
				retVal = groupCollection.SetObjectData(groupChange.groupId, *groupChange.groupPtr);
			}

			if (!retVal){
				SendErrorMessage(0, QStringLiteral("Unable to write the user group '%1'").arg(groupChange.name), s_messageSource);

				break;
			}
		}

		// Both sides of the membership are written, the users are written after their groups exist.
		if (retVal){
			for (const UserChange& userChange : userChanges){
				Q_ASSERT(userCollectionPtr != nullptr);

				if (userChange.isNew){
					retVal = !userCollectionPtr->InsertNewObject("User", userChange.name, userChange.description, userChange.userPtr.GetPtr(), userChange.userId).isEmpty();
				}
				else{
					// The user is read again, the changes made by the user administration since the snapshot are kept.
					imtbase::IObjectCollection::DataPtr currentDataPtr;
					istd::IChangeableUniquePtr userCopyPtr;
					if (userCollectionPtr->GetObjectData(userChange.userId, currentDataPtr) && currentDataPtr.IsValid()){
						userCopyPtr = currentDataPtr->CloneMe();
					}

					IUserInfo* userInfoPtr = dynamic_cast<IUserInfo*>(userCopyPtr.GetPtr());
					retVal = (userInfoPtr != nullptr);
					if (retVal){
						if (!userChange.sid.isEmpty() && userInfoPtr->GetSid().isEmpty()){
							userInfoPtr->SetSid(userChange.sid);
						}

						for (const QByteArray& groupId : userChange.removedGroupIds){
							userInfoPtr->RemoveFromGroup(groupId);
						}

						for (const QByteArray& groupId : userChange.addedGroupIds){
							userInfoPtr->AddToGroup(groupId);
						}

						retVal = userCollectionPtr->SetObjectData(userChange.userId, *userInfoPtr);
					}
				}

				if (!retVal){
					SendErrorMessage(0, QStringLiteral("Unable to write the user '%1'").arg(userChange.name), s_messageSource);

					break;
				}
			}
		}

		// The removal bypasses the group controller, the memberships of the removed groups are dropped in all users here,
		// also in the users not managed by LDAP and in cycles without a member snapshot.
		if (retVal && !removedGroupIds.isEmpty() && m_userCollectionCompPtr.IsValid()){
			retVal = RemoveGroupMemberships(*m_userCollectionCompPtr, removedGroupIds);
		}

		if (retVal && !removedGroupIds.isEmpty() && !groupCollection.RemoveElements(removedGroupIds)){
			SendErrorMessage(0, QStringLiteral("Unable to remove the user groups of the LDAP groups removed from the directory"), s_messageSource);

			retVal = false;
		}
	}

	if (isTransactionUsed){
		if (retVal){
			retVal = m_transactionManagerCompPtr->EndTransaction();
			if (!retVal){
				SendErrorMessage(0, QStringLiteral("Unable to commit the transaction, the changes of the LDAP groups are not stored"), s_messageSource);
			}
		}
		else{
			m_transactionManagerCompPtr->CancelTransaction();

			SendWarningMessage(0, QStringLiteral("The synchronization failed, all changes of this cycle were rolled back"), s_messageSource);
		}
	}
	else if (!retVal){
		SendWarningMessage(0, QStringLiteral("The synchronization failed, the changes written before the error are kept (no transaction manager connected)"), s_messageSource);
	}

	if (retVal){
		SendInfoMessage(
					0,
					QStringLiteral("LDAP groups synchronized: %1 groups created, %2 updated, %3 removed; %4 users created, %5 updated")
								.arg(createdGroupNames.count())
								.arg(updatedGroupNames.count())
								.arg(removedGroupNames.count())
								.arg(createdUserNames.count())
								.arg(updatedUserNames.count()),
					s_messageSource);

		const QList<QPair<QString, QStringList>> details = {
					{QStringLiteral("Created groups"), createdGroupNames},
					{QStringLiteral("Updated groups"), updatedGroupNames},
					{QStringLiteral("Removed groups"), removedGroupNames},
					{QStringLiteral("Created users"), createdUserNames},
					{QStringLiteral("Updated users"), updatedUserNames}};
		for (const QPair<QString, QStringList>& detail : details){
			if (!detail.second.isEmpty()){
				SendVerboseMessage(QStringLiteral("%1: %2").arg(detail.first, JoinNames(detail.second)), s_messageSource);
			}
		}
	}

	return retVal;
}


bool CLdapUserGroupSynchronizerComp::RemoveGroupMemberships(imtbase::IObjectCollection& userCollection, const imtbase::ICollectionInfo::Ids& groupIds) const
{
	static const QString s_messageSource = QStringLiteral("LDAP group synchronization");

	if (groupIds.isEmpty()){
		return true;
	}

	QByteArrayList groupIdList;
	for (const QByteArray& groupId : groupIds){
		groupIdList << groupId;
	}

	iprm::CParamsSet filterParams;

	istd::TUniqueInterfacePtr<CUserGroupFilter> groupFilterPtr = new CUserGroupFilter();
	groupFilterPtr->SetGroupIds(groupIdList);
	filterParams.SetEditableParameter(QByteArrayLiteral("GroupFilter"), groupFilterPtr.PopPtr(), true);

	// Only the current documents of the users are changed (default document state of the collection):
	// in a document database inactive documents are older revisions of a user, writing them back would revert the user.
	// Removed users cannot be written, they are not changed.
	istd::TUniqueInterfacePtr<imtbase::IObjectCollectionIterator> userIteratorPtr(
				userCollection.CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams));
	if (!userIteratorPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("Unable to read the users, the memberships of the removed user groups cannot be removed"), s_messageSource);

		return false;
	}

	// All changed users are prepared before the first write, the iteration is not affected by the writes.
	QList<QPair<QByteArray, imtbase::IObjectCollection::DataPtr>> changedUsers;
	QSet<QByteArray> readUserIds;
	while (userIteratorPtr->Next()){
		const QByteArray userId = userIteratorPtr->GetObjectId();
		if (readUserIds.contains(userId)){
			continue;
		}

		readUserIds.insert(userId);

		imtbase::IObjectCollection::DataPtr userDataPtr;
		istd::IChangeableUniquePtr userCopyPtr;
		if (userIteratorPtr->GetObjectData(userDataPtr) && userDataPtr.IsValid()){
			userCopyPtr = userDataPtr->CloneMe();
		}

		IUserInfo* userInfoPtr = dynamic_cast<IUserInfo*>(userCopyPtr.GetPtr());
		if (userInfoPtr == nullptr){
			SendErrorMessage(0, QStringLiteral("Unable to read the user '%1', the memberships of the removed user groups cannot be removed").arg(QString::fromUtf8(userId)), s_messageSource);

			return false;
		}

		bool isChanged = false;
		for (const QByteArray& groupId : groupIdList){
			if (userInfoPtr->RemoveFromGroup(groupId)){
				isChanged = true;
			}
		}

		if (isChanged){
			changedUsers << qMakePair(userId, imtbase::IObjectCollection::DataPtr::CreateFromUnique(std::move(userCopyPtr)));
		}
	}

	for (const QPair<QByteArray, imtbase::IObjectCollection::DataPtr>& changedUser : changedUsers){
		if (!userCollection.SetObjectData(changedUser.first, *changedUser.second)){
			SendErrorMessage(0, QStringLiteral("Unable to remove the memberships of the removed user groups from the user '%1'").arg(QString::fromUtf8(changedUser.first)), s_messageSource);

			return false;
		}
	}

	return true;
}


QString CLdapUserGroupSynchronizerComp::GetBaseDn() const
{
	if (!m_baseDnParamCompPtr.IsValid()){
		return QString();
	}

	return m_baseDnParamCompPtr->GetText().trimmed();
}


QString CLdapUserGroupSynchronizerComp::GetGroupNameFilter() const
{
	if (m_groupNameFilterParamCompPtr.IsValid()){
		return m_groupNameFilterParamCompPtr->GetText();
	}

	return m_groupNameFilterAttrPtr.IsValid() ? *m_groupNameFilterAttrPtr : QStringLiteral("*");
}


bool CLdapUserGroupSynchronizerComp::IsSynchronizationEnabled() const
{
	const int paramsCount = m_enableableParamsCompPtr.GetCount();
	for (int index = 0; index < paramsCount; ++index){
		const iprm::IEnableableParam* paramPtr = m_enableableParamsCompPtr[index];
		if (paramPtr != nullptr && !paramPtr->IsEnabled()){
			return false;
		}
	}

	return true;
}


bool CLdapUserGroupSynchronizerComp::IsSystemFlagStored() const
{
	if (!m_versionInfoCompPtr.IsValid()){
		return true;
	}

	quint32 imtCoreVersion = 0;
	if (!m_versionInfoCompPtr->GetVersionNumber(imtcore::VI_IMTCORE, imtCoreVersion)){
		return false;
	}

	return imtCoreVersion >= s_minSystemInfoImtCoreVersion;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CLdapUserGroupSynchronizerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!m_checkIntervalAttrPtr.IsValid() || *m_checkIntervalAttrPtr > 0){
		// Started after the application has created its components: the thread creates the components it uses too, and two
		// threads that create components of each other's compositions wait for each other forever. The application creates
		// them by its first event, which this component can precede: the start is queued once more when the events are handled
		if (QCoreApplication::instance() != nullptr){
			m_synchronizationThread.moveToThread(QCoreApplication::instance()->thread());
		}

		QMetaObject::invokeMethod(&m_synchronizationThread, [this](){
			QMetaObject::invokeMethod(&m_synchronizationThread, [this](){ m_synchronizationThread.start(); }, Qt::QueuedConnection);
		}, Qt::QueuedConnection);
	}
}


void CLdapUserGroupSynchronizerComp::OnComponentDestroyed()
{
	m_synchronizationThread.requestInterruption();
	m_synchronizationThread.wait();

	BaseClass::OnComponentDestroyed();
}


// public methods of the embedded class SynchronizationThread

CLdapUserGroupSynchronizerComp::SynchronizationThread::SynchronizationThread(CLdapUserGroupSynchronizerComp& parent)
	:m_parent(parent)
{
}


// protected methods of the embedded class SynchronizationThread

// reimplemented (QThread)

void CLdapUserGroupSynchronizerComp::SynchronizationThread::run()
{
	static const QString s_messageSource = QStringLiteral("LDAP group synchronization");

	const int interval = m_parent.m_checkIntervalAttrPtr.IsValid() ? *m_parent.m_checkIntervalAttrPtr : 60;

	m_parent.SendInfoMessage(
				0,
				QStringLiteral("LDAP group synchronization started: interval %1 s, system '%2', members %3, transaction %4, %5 enable parameters")
							.arg(interval)
							.arg(QString::fromUtf8(m_parent.m_ldapSystemIdAttrPtr.IsValid() ? *m_parent.m_ldapSystemIdAttrPtr : QByteArrayLiteral("Ldap")))
							.arg(m_parent.m_userCollectionCompPtr.IsValid() ? QStringLiteral("synchronized") : QStringLiteral("not synchronized (no user collection)"))
							.arg(m_parent.m_transactionManagerCompPtr.IsValid() ? QStringLiteral("used") : QStringLiteral("not used"))
							.arg(m_parent.m_enableableParamsCompPtr.GetCount()),
				s_messageSource);

	bool isVersionErrorReported = false;

	// Read errors are reported once per failure period and again when the reason changes.
	QString reportedReadError;
	QString reportedUserReadError;

	// The enabled state is reported when it changes, also the initial state.
	int reportedEnabledState = -1;

	while (!isInterruptionRequested()){
		const bool isEnabled = m_parent.IsSynchronizationEnabled();
		if (int(isEnabled) != reportedEnabledState){
			if (isEnabled){
				m_parent.SendInfoMessage(0, QStringLiteral("LDAP group synchronization is enabled"), s_messageSource);
			}
			else{
				QStringList disabledParams;
				for (int index = 0; index < m_parent.m_enableableParamsCompPtr.GetCount(); ++index){
					const iprm::IEnableableParam* paramPtr = m_parent.m_enableableParamsCompPtr[index];
					if (paramPtr != nullptr && !paramPtr->IsEnabled()){
						disabledParams << QString::number(index + 1);
					}
				}

				m_parent.SendInfoMessage(
							0,
							QStringLiteral("LDAP group synchronization is disabled by the settings (EnableableParams %1 of %2 disabled), the groups are not synchronized")
										.arg(disabledParams.join(QStringLiteral(", ")))
										.arg(m_parent.m_enableableParamsCompPtr.GetCount()),
							s_messageSource);
			}

			reportedEnabledState = int(isEnabled);
		}

		if (isEnabled){
			if (!m_parent.IsSystemFlagStored()){
				// The mirrored groups would be stored without the LDAP flag and could not be recognized again.
				if (!isVersionErrorReported){
					m_parent.SendErrorMessage(
								0,
								QStringLiteral("The user group storage does not support the system flag (ImtCore version %1 or later required), the LDAP groups are not synchronized").arg(s_minSystemInfoImtCoreVersion),
								s_messageSource);

					isVersionErrorReported = true;
				}
			}
			else{
				QElapsedTimer cycleTimer;
				cycleTimer.start();

				// Groups are only synchronized after a complete read, an unreachable directory must not remove them.
				// The base DN is read for every synchronization: a changed setting is used without restart.
				LdapGroups ldapGroups;
				QString readError;
				if (m_parent.ReadSynchronizedLdapGroups(ldapGroups, &readError)){
					if (!reportedReadError.isEmpty()){
						m_parent.SendInfoMessage(
									0,
									QStringLiteral("The LDAP groups can be read again, the groups are synchronized"),
									s_messageSource);

						reportedReadError.clear();
					}

					int matchingGroupCount = 0;
					for (const LdapGroup& ldapGroup : std::as_const(ldapGroups)){
						if (ldapGroup.isMatching){
							++matchingGroupCount;
						}
					}

					m_parent.SendVerboseMessage(
								QStringLiteral("Read %1 LDAP groups (%2 matching the name filter '%3') in %4 ms")
											.arg(ldapGroups.count())
											.arg(matchingGroupCount)
											.arg(m_parent.GetGroupNameFilter())
											.arg(cycleTimer.elapsed()),
								s_messageSource);

					if (matchingGroupCount == 0){
						m_parent.SendVerboseMessage(
									QStringLiteral("No LDAP group matches the name filter '%1' below '%2'. Check the name filter and the base DN")
												.arg(m_parent.GetGroupNameFilter(), m_parent.GetBaseDn()),
									s_messageSource);
					}

					// Without a complete user snapshot the members of the groups are kept unchanged.
					if (m_parent.m_userCollectionCompPtr.IsValid()){
						// Only the members of the mirrored groups are queried, not of all groups read for the snapshot.
						LdapGroups mirroredGroups;
						LdapUsers ldapUsers;
						QString userReadError;
						bool areUsersRead = m_parent.GetMirroredLdapGroups(ldapGroups, mirroredGroups);
						if (!areUsersRead){
							userReadError = QStringLiteral("the stored user groups cannot be read");
						}
						else{
							QElapsedTimer userTimer;
							userTimer.start();

							areUsersRead = ReadLdapUsers(m_parent.GetBaseDn(), mirroredGroups, ldapUsers, &userReadError);
							if (areUsersRead){
								m_parent.SendVerboseMessage(
											QStringLiteral("Read %1 LDAP users being members of %2 mirrored groups in %3 ms")
														.arg(ldapUsers.count())
														.arg(mirroredGroups.count())
														.arg(userTimer.elapsed()),
											s_messageSource);
							}
						}

						if (areUsersRead){
							if (!reportedUserReadError.isEmpty()){
								m_parent.SendInfoMessage(
											0,
											QStringLiteral("The LDAP users can be read again, the members of the groups are synchronized"),
											s_messageSource);

								reportedUserReadError.clear();
							}

							m_parent.SynchronizeGroups(ldapGroups, &ldapUsers);
						}
						else{
							if (userReadError != reportedUserReadError){
								m_parent.SendErrorMessage(
											0,
											QStringLiteral("Unable to read the LDAP users, the members of the user groups are not synchronized until the directory is available. Reason: %1").arg(userReadError),
											s_messageSource);

								reportedUserReadError = userReadError;
							}

							m_parent.SynchronizeGroups(ldapGroups);
						}
					}
					else{
						m_parent.SynchronizeGroups(ldapGroups);
					}

					m_parent.SendVerboseMessage(QStringLiteral("Synchronization cycle finished in %1 ms").arg(cycleTimer.elapsed()), s_messageSource);
				}
				else{
					if (readError.isEmpty()){
						readError = QStringLiteral("unknown error");
					}

					// Reported once per failure period and reason: the stored groups are kept and may become outdated.
					if (readError != reportedReadError){
						m_parent.SendErrorMessage(
									0,
									QStringLiteral("Unable to read the LDAP groups, the user groups are not synchronized until the directory is available. Reason: %1").arg(readError),
									s_messageSource);

						reportedReadError = readError;
					}
					else{
						m_parent.SendVerboseMessage(QStringLiteral("The LDAP groups still cannot be read: %1").arg(readError), s_messageSource);
					}
				}
			}
		}

		int count = interval;
		while (count-- > 0){
			if (isInterruptionRequested()){
				return;
			}

			QThread::sleep(1);
		}
	}
}


} // namespace imtauth

