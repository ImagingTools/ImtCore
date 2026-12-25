// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CPrivateFilePersistenceTest.h"


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QProcess>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>
#include <QtCore/QUuid>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <ifile/CFileNameParamComp.h>
#include <ilog/IMessageConsumer.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtfile/CPrivateAutoPersistenceComp.h>
#include <imtfile/CPrivateFilePersistenceComp.h>
#include <imtfile/CSystemConfigLocationComp.h>

#ifdef Q_OS_WIN
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <thread>
#include <vector>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <atomic>
#include <thread>
#include <unistd.h>
#ifdef Q_OS_MACOS
#include <sys/acl.h>
#endif
#endif


namespace
{


/**
	The data of the test: a text.
*/
class CTextData: virtual public istd::IChangeable
{
public:
	QByteArray text;
};


/**
	The text as the object of the automatic persistence.
*/
class CTextDataComp:
			public icomp::CComponentBase,
			public CTextData
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTextDataComp);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;
};


/**
	Persistence of the text as a serializer of files does it: the file is opened for writing (truncated) and read whole, the loaded
	object tells its observers about the change.
*/
class CTextPersistenceComp:
			public icomp::CComponentBase,
			virtual public ifile::IFilePersistence
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTextPersistenceComp);
		I_REGISTER_INTERFACE(ifile::IFilePersistence);
	I_END_COMPONENT;

	/**
		The serializer rejects the data before it writes anything.
	*/
	bool isFailing = false;

	mutable int saveCount = 0;

	/**
		The loads that reached the serializer: it opens the path that it gets.
	*/
	mutable int loadCount = 0;

	// reimplemented (ifile::IFilePersistence)
	bool IsOperationSupported(const istd::IChangeable* /*dataObjectPtr*/, const QString* /*filePathPtr*/, int /*flags*/, bool /*beQuiet*/) const override
	{
		return true;
	}

	OperationState LoadFromFile(istd::IChangeable& data, const QString& filePath, ibase::IProgressManager* /*progressManagerPtr*/) const override
	{
		++loadCount;

		QFile file(filePath);
		if (!file.open(QIODevice::ReadOnly)){
			return OS_FAILED;
		}

		istd::CChangeNotifier notifier(&data);
		dynamic_cast<CTextData&>(data).text = file.readAll();

		return OS_OK;
	}

	OperationState SaveToFile(const istd::IChangeable& data, const QString& filePath, ibase::IProgressManager* /*progressManagerPtr*/) const override
	{
		// The serializers of files check the extension
		if (isFailing || (QFileInfo(filePath).suffix() != QStringLiteral("xml"))){
			return OS_FAILED;
		}

		++saveCount;

		QFile file(filePath);
		if (!file.open(QIODevice::WriteOnly)){
			return OS_FAILED;
		}

		file.write(dynamic_cast<const CTextData&>(data).text);

		return OS_OK;
	}

	// reimplemented (ifile::IFileTypeInfo)
	bool GetFileExtensions(QStringList& result, const istd::IChangeable* /*dataObjectPtr*/, int /*flags*/, bool doAppend) const override
	{
		if (!doAppend){
			result.clear();
		}

		result << QStringLiteral("txt");

		return true;
	}

	QString GetTypeDescription(const QString* /*extensionPtr*/) const override
	{
		return QStringLiteral("Text");
	}
};


/**
	The log of the tests: the reasons why the persistence refuses a file or a folder go to the output of the test.
*/
class CTestLogComp:
			public icomp::CComponentBase,
			virtual public ilog::IMessageConsumer
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestLogComp);
		I_REGISTER_INTERFACE(ilog::IMessageConsumer);
	I_END_COMPONENT;

	/**
		The warnings and the errors.
	*/
	std::atomic<int> problemCount{0};

	// reimplemented (ilog::IMessageConsumer)
	bool IsMessageSupported(int /*messageCategory*/, int /*messageId*/, const istd::IInformationProvider* /*messagePtr*/) const override
	{
		return true;
	}

	void AddMessage(const MessagePtr& messagePtr) override
	{
		if (messagePtr.IsValid()){
			qWarning().noquote() << messagePtr->GetInformationDescription();

			if (messagePtr->GetInformationCategory() >= istd::IInformationProvider::IC_WARNING){
				++problemCount;
			}
		}
	}
};


/**
	The template of the temporary folder of a test. The folders above it must not be replaceable by other accounts, or every save is
	refused. The temporary folder of a build can be anywhere, for example under a folder that a group may write into or on another
	drive, whose root all the users may change. On Windows the local data folder of the account is in its profile, only the account
	and the system have access to it. On Unix /tmp belongs to root and has the sticky bit.
*/
QString GetTestRootTemplate()
{
#ifdef Q_OS_WIN
	const QString localDataPath = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
	if (!localDataPath.isEmpty() && QDir().mkpath(localDataPath)){
		return localDataPath + QStringLiteral("/imtfileTest-XXXXXX");
	}

	return QDir::tempPath() + QStringLiteral("/imtfileTest-XXXXXX");
#else
	return QStringLiteral("/tmp/imtfileTest-XXXXXX");
#endif
}


/**
	The loader of the automatic persistence, through which another program writes the file right after each save: before the saver
	could read the file back.
*/
class CInterferedPersistenceComp:
			public icomp::CComponentBase,
			virtual public ifile::IFilePersistence,
			virtual public imtfile::ISavedFileDigestProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CInterferedPersistenceComp);
		I_REGISTER_INTERFACE(ifile::IFilePersistence);
		I_REGISTER_INTERFACE(imtfile::ISavedFileDigestProvider);
		I_ASSIGN(m_persistenceCompPtr, "Persistence", "Persistence that writes and reads the file", true, "Persistence");
		I_ASSIGN_TO(m_digestProviderCompPtr, m_persistenceCompPtr, true);
	I_END_COMPONENT;

	/**
		The contents that the other program writes after the next save.
	*/
	mutable QByteArray otherText;

	// reimplemented (imtfile::ISavedFileDigestProvider)
	QByteArray GetSavedFileDigest(const QString& filePath) const override
	{
		return m_digestProviderCompPtr->GetSavedFileDigest(filePath);
	}

	// reimplemented (ifile::IFilePersistence)
	bool IsOperationSupported(const istd::IChangeable* dataObjectPtr, const QString* filePathPtr, int flags, bool beQuiet) const override
	{
		return m_persistenceCompPtr->IsOperationSupported(dataObjectPtr, filePathPtr, flags, beQuiet);
	}

	OperationState LoadFromFile(istd::IChangeable& data, const QString& filePath, ibase::IProgressManager* progressManagerPtr) const override
	{
		return m_persistenceCompPtr->LoadFromFile(data, filePath, progressManagerPtr);
	}

	OperationState SaveToFile(const istd::IChangeable& data, const QString& filePath, ibase::IProgressManager* progressManagerPtr) const override
	{
		const OperationState retVal = m_persistenceCompPtr->SaveToFile(data, filePath, progressManagerPtr);
		if ((retVal == OS_OK) && !otherText.isEmpty()){
			// The file of the owner is written in place: it stays private
			QFile file(filePath);
			if (file.open(QIODevice::WriteOnly)){
				file.write(otherText);
			}

			otherText.clear();
		}

		return retVal;
	}

	// reimplemented (ifile::IFileTypeInfo)
	bool GetFileExtensions(QStringList& result, const istd::IChangeable* dataObjectPtr, int flags, bool doAppend) const override
	{
		return m_persistenceCompPtr->GetFileExtensions(result, dataObjectPtr, flags, doAppend);
	}

	QString GetTypeDescription(const QString* extensionPtr) const override
	{
		return m_persistenceCompPtr->GetTypeDescription(extensionPtr);
	}

private:
	I_REF(ifile::IFilePersistence, m_persistenceCompPtr);
	I_REF(imtfile::ISavedFileDigestProvider, m_digestProviderCompPtr);
};


typedef icomp::TSimSharedComponentPtr<CTestLogComp> TestLog;
typedef icomp::TSimSharedComponentPtr<CTextPersistenceComp> TextPersistence;
typedef icomp::TSimSharedComponentPtr<ifile::CFileNameParamComp> FilePath;
typedef icomp::TSimComponentWrap<imtfile::CPrivateFilePersistenceComp> PrivatePersistence;


/**
	The private persistence of a file in a folder of the test.
*/
struct SPersistence
{
	/**
		\param areAdministratorsTrusted	the data of the computer (\c TrustAdministrators).
		\param pathType					the type of the path of \c FilePath (ifile::IFileNameParam::PathType).
	*/
	explicit SPersistence(const QString& path, bool areAdministratorsTrusted = false, int pathType = ifile::IFileNameParam::PT_FILE)
	{
		log->InitComponent();

		slave->InitComponent();

		filePath->SetIntAttr("PathType", pathType);
		filePath->InitComponent();
		filePath->SetPath(path);

		persistence.SetRef("Log", log);
		persistence.SetRef("SlavePersistence", slave);
		persistence.SetRef("FilePath", filePath);
		persistence.SetBoolAttr("TrustAdministrators", areAdministratorsTrusted);
		persistence.InitComponent();
	}

	TestLog log;
	TextPersistence slave;
	FilePath filePath;
	PrivatePersistence persistence;
};


typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<CTextDataComp>> TextObject;
typedef icomp::TSimSharedComponentPtr<imtfile::CPrivateFilePersistenceComp> PrivatePersistencePtr;
typedef icomp::TSimSharedComponentPtr<CInterferedPersistenceComp> InterferedPersistence;
typedef icomp::TSimComponentWrap<imtfile::CPrivateAutoPersistenceComp> PrivateAutoPersistence;


/**
	The text kept in a private file by the automatic persistence, as the settings of an application are. Another program can write
	the file right after a save (\c interferedLoader).
*/
struct SAutoPersistence
{
	SAutoPersistence(const QString& path, bool autoReload, bool storeOnBegin = true)
	{
		log->InitComponent();

		slave->InitComponent();

		filePath->InitComponent();
		filePath->SetPath(path);

		loader->SetRef("Log", log);
		loader->SetRef("SlavePersistence", slave);
		loader->SetRef("FilePath", filePath);
		loader->InitComponent();

		interferedLoader->SetRef("Persistence", loader);
		interferedLoader->InitComponent();

		object->InitComponent();

		persistence.SetRef("Log", log);
		persistence.SetRef("Object", object);
		persistence.SetRef("FileLoader", interferedLoader);
		persistence.SetRef("SavedFileDigestProvider", interferedLoader);
		persistence.SetRef("FilePath", filePath);
		persistence.SetBoolAttr("StoreOnBegin", storeOnBegin);
		persistence.SetBoolAttr("AutoReload", autoReload);
		persistence.InitComponent();
	}

	void SetText(const QByteArray& text, const istd::IChangeable::ChangeSet& changeSet = istd::IChangeable::GetAnyChange())
	{
		istd::CChangeNotifier notifier(&*object, &changeSet);
		object->text = text;
	}

	TestLog log;
	TextPersistence slave;
	FilePath filePath;
	PrivatePersistencePtr loader;
	InterferedPersistence interferedLoader;
	TextObject object;
	PrivateAutoPersistence persistence;
};


/**
	The automatic persistence of a composition that lacks references: the digests of the saves (\c SavedFileDigestProvider) and, if
	\c hasLoader is \c false, the loader. The automatic persistence has its own log.
*/
struct SIncompleteAutoPersistence
{
	SIncompleteAutoPersistence(const QString& path, bool autoReload, bool hasLoader = true)
	{
		log->InitComponent();
		loaderLog->InitComponent();

		slave->InitComponent();

		filePath->InitComponent();
		filePath->SetPath(path);

		loader->SetRef("Log", loaderLog);
		loader->SetRef("SlavePersistence", slave);
		loader->SetRef("FilePath", filePath);
		loader->InitComponent();

		object->InitComponent();

		persistence.SetRef("Log", log);
		persistence.SetRef("Object", object);
		if (hasLoader){
			persistence.SetRef("FileLoader", loader);
		}
		persistence.SetRef("FilePath", filePath);
		persistence.SetBoolAttr("AutoReload", autoReload);
		persistence.InitComponent();
	}

	TestLog log;
	TestLog loaderLog;
	TextPersistence slave;
	FilePath filePath;
	PrivatePersistencePtr loader;
	TextObject object;
	PrivateAutoPersistence persistence;
};


QByteArray ReadFile(const QString& path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)){
		return QByteArray();
	}

	return file.readAll();
}


/**
	The access of the other accounts to a file or a folder of the test.
*/
enum Access
{
	/**
		Unix: mode 700 (600 for a file); Windows: this account, the system and the administrators only, nothing inherited.
	*/
	A_OWNER_ONLY,

	/**
		The others can read (and open a folder), not change. Unix: mode 755 (644); Windows: Everyone may read and execute.
	*/
	A_READABLE_BY_OTHERS,

	/**
		A folder that the others can change, also delete and rename what is in it. Unix: mode 777; Windows: Everyone has full
		control.
	*/
	A_REPLACEABLE_BY_OTHERS,

	/**
		A folder of the owner only, but the new files in it are readable by the others. macOS: the inherited entry of the access
		list; Windows: the entry for the files only. Linux has no such access: the mode of a new file limits its access list.
	*/
	A_FILES_READABLE_BY_OTHERS
};


#ifdef Q_OS_WIN


/**
	The account of the process as SDDL.
*/
QString GetUserSidString()
{
	HANDLE token = nullptr;
	if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)){
		return QString();
	}

	QString retVal;

	DWORD size = 0;
	::GetTokenInformation(token, TokenUser, nullptr, 0, &size);
	std::vector<BYTE> tokenUser(size);
	LPWSTR sidStringPtr = nullptr;
	if (		(size > 0) &&
				::GetTokenInformation(token, TokenUser, tokenUser.data(), size, &size) &&
				::ConvertSidToStringSidW(reinterpret_cast<const TOKEN_USER*>(tokenUser.data())->User.Sid, &sidStringPtr)){
		retVal = QString::fromWCharArray(sidStringPtr);

		::LocalFree(sidStringPtr);
	}

	::CloseHandle(token);

	return retVal;
}


bool SetAccess(const QString& path, Access access)
{
	const QString userSid = GetUserSidString();
	if (userSid.isEmpty()){
		return false;
	}

	const bool isFolder = QFileInfo(path).isDir();
	const QString inheritance = isFolder ? QStringLiteral("OICI") : QString();

	// The protected list (P): nothing is inherited from the parent folder
	QString sddl = QStringLiteral("D:P(A;%1;FA;;;%2)(A;%1;FA;;;SY)(A;%1;FA;;;BA)").arg(inheritance, userSid);
	switch (access){
	case A_OWNER_ONLY:
		break;

	case A_READABLE_BY_OTHERS:
		sddl += QStringLiteral("(A;%1;FRFX;;;WD)").arg(inheritance);
		break;

	case A_REPLACEABLE_BY_OTHERS:
		sddl += QStringLiteral("(A;%1;FA;;;WD)").arg(inheritance);
		break;

	case A_FILES_READABLE_BY_OTHERS:
		sddl += QStringLiteral("(A;OIIO;FR;;;WD)");
		break;
	}

	PSECURITY_DESCRIPTOR descriptorPtr = nullptr;
	if (!::ConvertStringSecurityDescriptorToSecurityDescriptorW(reinterpret_cast<LPCWSTR>(sddl.utf16()), SDDL_REVISION_1, &descriptorPtr, nullptr)){
		return false;
	}

	BOOL isPresent = FALSE;
	BOOL isDefaulted = FALSE;
	PACL daclPtr = nullptr;
	const std::wstring nativePath = QDir::toNativeSeparators(path).toStdWString();
	const bool retVal =
				::GetSecurityDescriptorDacl(descriptorPtr, &isPresent, &daclPtr, &isDefaulted) &&
				(::SetNamedSecurityInfoW(
							const_cast<LPWSTR>(nativePath.c_str()),
							SE_FILE_OBJECT,
							DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
							nullptr,
							nullptr,
							daclPtr,
							nullptr) == ERROR_SUCCESS);

	::LocalFree(descriptorPtr);

	return retVal;
}


/**
	Only this account, the system and the administrators have any access, also to the new files of a folder, and nothing is inherited
	from the parent folder.
*/
bool IsOwnerOnly(const QString& path)
{
	const QStringList privateSids = {GetUserSidString(), QStringLiteral("S-1-5-18"), QStringLiteral("S-1-5-32-544")};

	PACL daclPtr = nullptr;
	PSECURITY_DESCRIPTOR descriptorPtr = nullptr;
	const std::wstring nativePath = QDir::toNativeSeparators(path).toStdWString();
	if (::GetNamedSecurityInfoW(nativePath.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &daclPtr, nullptr, &descriptorPtr) != ERROR_SUCCESS){
		return false;
	}

	SECURITY_DESCRIPTOR_CONTROL control = 0;
	DWORD revision = 0;
	bool retVal =
				(daclPtr != nullptr) &&
				::GetSecurityDescriptorControl(descriptorPtr, &control, &revision) &&
				((control & SE_DACL_PROTECTED) != 0);

	for (DWORD index = 0; retVal && (index < daclPtr->AceCount); ++index){
		ACE_HEADER* headerPtr = nullptr;
		LPWSTR sidStringPtr = nullptr;
		retVal =
					::GetAce(daclPtr, index, reinterpret_cast<LPVOID*>(&headerPtr)) &&
					(headerPtr->AceType == ACCESS_ALLOWED_ACE_TYPE) &&
					::ConvertSidToStringSidW(&reinterpret_cast<ACCESS_ALLOWED_ACE*>(headerPtr)->SidStart, &sidStringPtr);
		if (retVal){
			retVal = privateSids.contains(QString::fromWCharArray(sidStringPtr));

			::LocalFree(sidStringPtr);
		}
	}

	::LocalFree(descriptorPtr);

	return retVal;
}


/**
	The accounts of the entries that allow something, as SDDL.
*/
QStringList GetAccessSidStrings(const QString& path)
{
	QStringList retVal;

	PACL daclPtr = nullptr;
	PSECURITY_DESCRIPTOR descriptorPtr = nullptr;
	const std::wstring nativePath = QDir::toNativeSeparators(path).toStdWString();
	if (::GetNamedSecurityInfoW(nativePath.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &daclPtr, nullptr, &descriptorPtr) != ERROR_SUCCESS){
		return retVal;
	}

	for (DWORD index = 0; (daclPtr != nullptr) && (index < daclPtr->AceCount); ++index){
		ACE_HEADER* headerPtr = nullptr;
		LPWSTR sidStringPtr = nullptr;
		if (		::GetAce(daclPtr, index, reinterpret_cast<LPVOID*>(&headerPtr)) &&
					(headerPtr->AceType == ACCESS_ALLOWED_ACE_TYPE) &&
					::ConvertSidToStringSidW(&reinterpret_cast<ACCESS_ALLOWED_ACE*>(headerPtr)->SidStart, &sidStringPtr)){
			retVal.append(QString::fromWCharArray(sidStringPtr));

			::LocalFree(sidStringPtr);
		}
	}

	::LocalFree(descriptorPtr);

	return retVal;
}


QString GetOwnerSidString(const QString& path)
{
	PSID ownerSidPtr = nullptr;
	PSECURITY_DESCRIPTOR descriptorPtr = nullptr;
	const std::wstring nativePath = QDir::toNativeSeparators(path).toStdWString();
	if (::GetNamedSecurityInfoW(nativePath.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &ownerSidPtr, nullptr, nullptr, nullptr, &descriptorPtr) != ERROR_SUCCESS){
		return QString();
	}

	QString retVal;

	LPWSTR sidStringPtr = nullptr;
	if (::ConvertSidToStringSidW(ownerSidPtr, &sidStringPtr)){
		retVal = QString::fromWCharArray(sidStringPtr);

		::LocalFree(sidStringPtr);
	}

	::LocalFree(descriptorPtr);

	return retVal;
}


/**
	The process has the rights of the administrators: the system, or an administrator started "as administrator".
*/
bool IsProcessAdministrator()
{
	BYTE administratorsSid[SECURITY_MAX_SID_SIZE];
	DWORD size = sizeof(administratorsSid);
	BOOL isMember = FALSE;

	return ::CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, administratorsSid, &size) && ::CheckTokenMembership(nullptr, administratorsSid, &isMember) && (isMember != FALSE);
}


#else


bool SetAccess(const QString& path, Access access)
{
	const bool isFolder = QFileInfo(path).isDir();

	mode_t mode = isFolder ? 0700 : 0600;
	switch (access){
	case A_OWNER_ONLY:
	case A_FILES_READABLE_BY_OTHERS:
		break;

	case A_READABLE_BY_OTHERS:
		mode = isFolder ? 0755 : 0644;
		break;

	case A_REPLACEABLE_BY_OTHERS:
		mode = 0777;
		break;
	}

	if (::chmod(QFile::encodeName(path).constData(), mode) != 0){
		return false;
	}

#ifdef Q_OS_MACOS
	// The access list gives its rights before the mode: an empty one removes them
	acl_t acl = ::acl_init(0);
	const bool isAclRemoved = (acl != nullptr) && (::acl_set_file(QFile::encodeName(path).constData(), ACL_TYPE_EXTENDED, acl) == 0);
	::acl_free(acl);
	if (!isAclRemoved){
		return false;
	}
#endif

	if (access != A_FILES_READABLE_BY_OTHERS){
		return true;
	}

#ifdef Q_OS_MACOS
	return QProcess::execute(QStringLiteral("/bin/chmod"), {QStringLiteral("+a"), QStringLiteral("everyone allow read,file_inherit,only_inherit"), path}) == 0;
#else
	return false;
#endif
}


/**
	Only the owner has any access: by the mode and (macOS) by the access list.
*/
bool IsOwnerOnly(const QString& path)
{
	const QFileDevice::Permissions sharedPermissions =
				QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup |
				QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
	if ((QFile::permissions(path) & sharedPermissions) != 0){
		return false;
	}

#ifdef Q_OS_MACOS
	acl_t acl = ::acl_get_file(QFile::encodeName(path).constData(), ACL_TYPE_EXTENDED);
	if (acl != nullptr){
		::acl_free(acl);

		return false;
	}
#endif

	return true;
}


#endif


bool WriteFile(const QString& path, const QByteArray& text)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)){
		return false;
	}

	return file.write(text) == text.size();
}


/**
	Write a file that other accounts can read.
*/
bool WriteShared(const QString& path, const QByteArray& text)
{
	return WriteFile(path, text) && SetAccess(path, A_READABLE_BY_OTHERS);
}


bool MakeFolder(const QString& path, Access access)
{
	return QDir().mkpath(path) && SetAccess(path, access);
}


} // namespace


// The folders of the tests must be in a trusted place, or every save is refused: the reason tells what to change on the computer
void CPrivateFilePersistenceTest::initTestCase()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY2(root.isValid(), qPrintable(root.errorString()));

	QString errorMessage;
	if (!imtfile::CPrivateFilePersistenceComp::EnsurePrivateFolder(root.filePath(QStringLiteral("Private")), errorMessage)){
		QFAIL(qPrintable(QStringLiteral("The folder of the tests '%1' is not trusted: %2").arg(root.path(), errorMessage)));
	}
}


// The folder that does not exist is created for its owner only, the file is readable by its owner only
void CPrivateFilePersistenceTest::SaveCreatesPrivateFolderAndFileTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString folderPath = root.filePath(QStringLiteral("Company/Application"));
	const QString filePath = folderPath + QStringLiteral("/Secrets.xml");

	SPersistence persistence(filePath);
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);

	QVERIFY(IsOwnerOnly(folderPath));
	QVERIFY(IsOwnerOnly(filePath));

	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_OK);
	QCOMPARE(loaded.text, QByteArray("secret"));
}


// A file that other users could read is replaced by a new file of the owner, not written in place
void CPrivateFilePersistenceTest::SaveReplacesSharedFileTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	QVERIFY(SetAccess(root.path(), A_OWNER_ONLY));
	const QString filePath = root.filePath(QStringLiteral("Secrets.xml"));
	QVERIFY(WriteShared(filePath, "old"));
	QVERIFY(!IsOwnerOnly(filePath));

	SPersistence persistence(filePath);
	CTextData data;
	data.text = "new";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);

	QVERIFY(IsOwnerOnly(filePath));
	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_OK);
	QCOMPARE(loaded.text, QByteArray("new"));
}


// Another program keeps the file open for a moment and does not allow to delete it (as an antivirus checks a new file): the save
// waits for it and replaces the file when it is closed
void CPrivateFilePersistenceTest::SaveWaitsForBrieflyOpenFileTest()
{
#ifndef Q_OS_WIN
	QSKIP("Unix replaces a file that other programs have open");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	SPersistence persistence(filePath);
	CTextData data;
	data.text = "old";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);

	const std::wstring nativePath = QDir::toNativeSeparators(filePath).toStdWString();
	const HANDLE fileHandle = ::CreateFileW(nativePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	QVERIFY(fileHandle != INVALID_HANDLE_VALUE);

	std::thread otherProgram([fileHandle](){
		std::this_thread::sleep_for(std::chrono::milliseconds(300));

		::CloseHandle(fileHandle);
	});

	data.text = "new";
	const ifile::IFilePersistence::OperationState state = persistence.persistence.SaveToFile(data);
	otherProgram.join();

	QCOMPARE(state, ifile::IFilePersistence::OS_OK);
	QCOMPARE(ReadFile(filePath), QByteArray("new"));
#endif
}


// The file stays open by another program: the save fails after a while, the file keeps the data of the last save and the working
// file is removed
void CPrivateFilePersistenceTest::SaveFailsWhileFileIsKeptOpenTest()
{
#ifndef Q_OS_WIN
	QSKIP("Unix replaces a file that other programs have open");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString folderPath = root.filePath(QStringLiteral("Private"));
	const QString filePath = folderPath + QStringLiteral("/Secrets.xml");

	SPersistence persistence(filePath);
	CTextData data;
	data.text = "old";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);

	const std::wstring nativePath = QDir::toNativeSeparators(filePath).toStdWString();
	const HANDLE fileHandle = ::CreateFileW(nativePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	QVERIFY(fileHandle != INVALID_HANDLE_VALUE);

	data.text = "new";
	const ifile::IFilePersistence::OperationState state = persistence.persistence.SaveToFile(data);
	::CloseHandle(fileHandle);

	QCOMPARE(state, ifile::IFilePersistence::OS_FAILED);
	QCOMPARE(ReadFile(filePath), QByteArray("old"));
	QCOMPARE(QDir(folderPath).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("Secrets.xml")});
#endif
}


// The serializer rejects the data: the file keeps the data of the last save, nothing else is left in the folder
void CPrivateFilePersistenceTest::SaveKeepsFileOnFailureTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString folderPath = root.filePath(QStringLiteral("Private"));
	const QString filePath = folderPath + QStringLiteral("/Secrets.xml");

	SPersistence persistence(filePath);
	CTextData data;
	data.text = "old";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);

	persistence.slave->isFailing = true;
	data.text = "new";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);

	QCOMPARE(ReadFile(filePath), QByteArray("old"));
	QCOMPARE(QDir(folderPath).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("Secrets.xml")});
}


// A file in another folder (the temporary folder of ifile::CAutoPersistenceComp) is neither written nor read
void CPrivateFilePersistenceTest::OtherFolderIsRefusedTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));
	const QString otherPath = root.filePath(QStringLiteral("Secrets.xml"));

	SPersistence persistence(filePath);
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data, otherPath), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(!QFileInfo::exists(otherPath));

	QVERIFY(WriteShared(otherPath, "planted"));
	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded, otherPath), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(loaded.text.isEmpty());
}


// Another account could replace the private folder in a folder above it that everybody can change: nothing is saved there. The
// folder above that the others can only read is accepted
void CPrivateFilePersistenceTest::ReplaceableParentFolderIsRefusedTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString sharedPath = root.filePath(QStringLiteral("Shared"));
	QVERIFY(MakeFolder(sharedPath, A_REPLACEABLE_BY_OTHERS));

	SPersistence persistence(sharedPath + QStringLiteral("/Company/Private/Secrets.xml"));
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);

	// The folders that exist are checked before the missing ones are created: nothing is left in a refused folder
	QVERIFY(!QFileInfo::exists(sharedPath + QStringLiteral("/Company")));

#ifndef Q_OS_WIN
	// With the sticky bit (as /tmp has) only the owner of an entry can delete or rename it
	QCOMPARE(::chmod(QFile::encodeName(sharedPath).constData(), 01777), 0);
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
#endif

	QVERIFY(SetAccess(sharedPath, A_READABLE_BY_OTHERS));
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QVERIFY(IsOwnerOnly(sharedPath + QStringLiteral("/Company/Private")));
	QVERIFY(IsOwnerOnly(sharedPath + QStringLiteral("/Company/Private/Secrets.xml")));
}


// A link to the private folder in a folder that everybody can change could be replaced by another account (with a link to its own
// folder): the folders are checked on the way to the link as well, not only on the way to the folder it points to
void CPrivateFilePersistenceTest::LinkInReplaceableFolderIsRefusedTest()
{
#ifdef Q_OS_WIN
	QSKIP("The links of Unix are tested");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString privatePath = root.filePath(QStringLiteral("Real/Private"));
	QVERIFY(MakeFolder(privatePath, A_OWNER_ONLY));
	const QString sharedPath = root.filePath(QStringLiteral("Shared"));
	QVERIFY(MakeFolder(sharedPath, A_REPLACEABLE_BY_OTHERS));
	const QString linkPath = sharedPath + QStringLiteral("/Link");
	QVERIFY(QFile::link(privatePath, linkPath));

	SPersistence persistence(linkPath + QStringLiteral("/Secrets.xml"));
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(QDir(privatePath).entryList(QDir::Files | QDir::Hidden).isEmpty());

	QVERIFY(WriteFile(privatePath + QStringLiteral("/Secrets.xml"), "secret"));
	QVERIFY(SetAccess(privatePath + QStringLiteral("/Secrets.xml"), A_OWNER_ONLY));
	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(loaded.text.isEmpty());

	// With the sticky bit only the owner of the link can replace it
	QCOMPARE(::chmod(QFile::encodeName(sharedPath).constData(), 01777), 0);
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_OK);
	QCOMPARE(loaded.text, QByteArray("secret"));

	QVERIFY(SetAccess(sharedPath, A_READABLE_BY_OTHERS));
	data.text = "new";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QCOMPARE(ReadFile(privatePath + QStringLiteral("/Secrets.xml")), QByteArray("new"));
#endif
}


// The private folder gives the others the access to its new files (an inherited entry of its access list): the folder is refused
// before any file is created in it, the data are not written
void CPrivateFilePersistenceTest::InheritedAccessIsRefusedTest()
{
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
	QSKIP("The mode of a new file limits its access list on Linux");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString folderPath = root.filePath(QStringLiteral("Private"));
	QVERIFY(MakeFolder(folderPath, A_FILES_READABLE_BY_OTHERS));

	SPersistence persistence(folderPath + QStringLiteral("/Secrets.xml"));
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);
	QCOMPARE(persistence.slave->saveCount, 0);
	QVERIFY(QDir(folderPath).entryList(QDir::Files | QDir::Hidden).isEmpty());

	QVERIFY(SetAccess(folderPath, A_OWNER_ONLY));
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QVERIFY(IsOwnerOnly(folderPath + QStringLiteral("/Secrets.xml")));
#endif
}


// A link leads to a link in a folder that everybody can change, that one to the private folder: the others could replace the link in
// the middle. The folders are checked on the whole way that the links lead, not only on the written path and at its end
void CPrivateFilePersistenceTest::LinkChainThroughReplaceableFolderIsRefusedTest()
{
#ifdef Q_OS_WIN
	QSKIP("The links of Unix are tested, a junction on Windows is refused (JunctionIsRefusedTest)");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString privatePath = root.filePath(QStringLiteral("Real/Private"));
	QVERIFY(MakeFolder(privatePath, A_OWNER_ONLY));
	const QString sharedPath = root.filePath(QStringLiteral("Shared"));
	QVERIFY(MakeFolder(sharedPath, A_REPLACEABLE_BY_OTHERS));
	const QString safePath = root.filePath(QStringLiteral("Safe"));
	QVERIFY(MakeFolder(safePath, A_READABLE_BY_OTHERS));
	QVERIFY(QFile::link(privatePath, sharedPath + QStringLiteral("/Bridge")));
	QVERIFY(QFile::link(sharedPath + QStringLiteral("/Bridge"), safePath + QStringLiteral("/Link")));

	SPersistence persistence(safePath + QStringLiteral("/Link/Secrets.xml"));
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(QDir(privatePath).entryList(QDir::Files | QDir::Hidden).isEmpty());

	QVERIFY(SetAccess(sharedPath, A_READABLE_BY_OTHERS));
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QCOMPARE(ReadFile(privatePath + QStringLiteral("/Secrets.xml")), QByteArray("secret"));
#endif
}


// The access of a junction is read from the folder that it leads to, the folders on the way there are not checked: a path with a
// junction is refused, the path of the folder itself is accepted
void CPrivateFilePersistenceTest::JunctionIsRefusedTest()
{
#ifndef Q_OS_WIN
	QSKIP("Junctions are of Windows, the links of Unix are resolved and checked (LinkChainThroughReplaceableFolderIsRefusedTest)");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString privatePath = root.filePath(QStringLiteral("Real/Private"));
	QVERIFY(MakeFolder(privatePath, A_OWNER_ONLY));
	const QString junctionPath = root.filePath(QStringLiteral("Junction"));
	QCOMPARE(QProcess::execute(
				QStringLiteral("cmd.exe"),
				{QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), QDir::toNativeSeparators(junctionPath), QDir::toNativeSeparators(privatePath)}), 0);

	SPersistence persistence(junctionPath + QStringLiteral("/Secrets.xml"));
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(QDir(privatePath).entryList(QDir::Files | QDir::Hidden).isEmpty());

	SPersistence directPersistence(privatePath + QStringLiteral("/Secrets.xml"));
	QCOMPARE(directPersistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);

	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(loaded.text.isEmpty());
	QCOMPARE(directPersistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_OK);
	QCOMPARE(loaded.text, QByteArray("secret"));
#endif
}


// The digest of a save is the one of the contents written, a failed save keeps the digest of the last one. A file of another folder
// has none
void CPrivateFilePersistenceTest::SavedFileDigestTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	SPersistence persistence(filePath);
	const imtfile::ISavedFileDigestProvider& digestProvider = persistence.persistence;
	QVERIFY(digestProvider.GetSavedFileDigest(filePath).isEmpty());

	CTextData data;
	data.text = "old";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	const QByteArray oldDigest = QCryptographicHash::hash("old", QCryptographicHash::Sha256);
	QCOMPARE(digestProvider.GetSavedFileDigest(filePath), oldDigest);
	QCOMPARE(digestProvider.GetSavedFileDigest(QString()), oldDigest);
	QCOMPARE(QCryptographicHash::hash(ReadFile(filePath), QCryptographicHash::Sha256), oldDigest);

	persistence.slave->isFailing = true;
	data.text = "new";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);
	QCOMPARE(digestProvider.GetSavedFileDigest(filePath), oldDigest);

	QVERIFY(digestProvider.GetSavedFileDigest(root.filePath(QStringLiteral("Secrets.xml"))).isEmpty());
}


// A file that other users can read is not loaded: its secrets are not secret any more
void CPrivateFilePersistenceTest::LoadRefusesSharedFileTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	QVERIFY(SetAccess(root.path(), A_OWNER_ONLY));
	const QString filePath = root.filePath(QStringLiteral("Secrets.xml"));
	QVERIFY(WriteShared(filePath, "secret"));

	SPersistence persistence(filePath);
	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(loaded.text.isEmpty());

	QVERIFY(SetAccess(filePath, A_OWNER_ONLY));
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_OK);
	QCOMPARE(loaded.text, QByteArray("secret"));
}


// A folder that other users can open is not trusted either: the file is neither loaded nor saved
void CPrivateFilePersistenceTest::LoadRefusesSharedFolderTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	QVERIFY(SetAccess(root.path(), A_READABLE_BY_OTHERS));
	const QString filePath = root.filePath(QStringLiteral("Secrets.xml"));
	QVERIFY(WriteFile(filePath, "secret"));
	QVERIFY(SetAccess(filePath, A_OWNER_ONLY));

	SPersistence persistence(filePath);
	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(loaded.text.isEmpty());

	CTextData data;
	data.text = "new";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);
}


// A file that does not exist is not given to the serializer: another account could put a file there before the serializer opens it
void CPrivateFilePersistenceTest::LoadOfMissingFileDoesNotReachSlaveTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	QVERIFY(SetAccess(root.path(), A_OWNER_ONLY));
	const QString filePath = root.filePath(QStringLiteral("Secrets.xml"));

	SPersistence persistence(filePath);
	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_FAILED);
	QCOMPARE(persistence.slave->loadCount, 0);
}


// A link in place of the file is refused even if it leads nowhere: Qt takes it for no file, but another account could create what it
// leads to before the serializer opens it
void CPrivateFilePersistenceTest::LoadRefusesDanglingLinkTest()
{
#ifdef Q_OS_WIN
	QSKIP("A link to a file needs a privilege on Windows");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	QVERIFY(SetAccess(root.path(), A_OWNER_ONLY));
	const QString filePath = root.filePath(QStringLiteral("Secrets.xml"));
	const QString targetPath = root.filePath(QStringLiteral("Planted.xml"));
	QVERIFY(QFile::link(targetPath, filePath));

	SPersistence persistence(filePath);
	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_FAILED);
	QCOMPARE(persistence.slave->loadCount, 0);

	// What the link leads to appears: the link is still refused
	QVERIFY(WriteFile(targetPath, "planted"));
	QVERIFY(SetAccess(targetPath, A_OWNER_ONLY));
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_FAILED);
	QCOMPARE(persistence.slave->loadCount, 0);
	QVERIFY(loaded.text.isEmpty());
#endif
}


// The question whether a file can be loaded is answered as the load answers it: the caller does not read a file that is not loaded
void CPrivateFilePersistenceTest::OperationSupportChecksFileToLoadTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	QVERIFY(SetAccess(root.path(), A_OWNER_ONLY));
	const QString filePath = root.filePath(QStringLiteral("Secrets.xml"));
	const QString missingPath = root.filePath(QStringLiteral("Missing.xml"));
	QVERIFY(WriteShared(filePath, "secret"));

	SPersistence persistence(filePath);
	CTextData data;
	const int loadFlags = ifile::IFilePersistence::QF_LOAD | ifile::IFilePersistence::QF_FILE;
	QVERIFY(!persistence.persistence.IsOperationSupported(&data, &filePath, loadFlags));

	QVERIFY(SetAccess(filePath, A_OWNER_ONLY));
	QVERIFY(persistence.persistence.IsOperationSupported(&data, &filePath, loadFlags));

	// Nothing to load; the save checks the path itself
	QVERIFY(!persistence.persistence.IsOperationSupported(&data, &missingPath, loadFlags));
	QVERIFY(persistence.persistence.IsOperationSupported(&data, &missingPath, ifile::IFilePersistence::QF_SAVE | ifile::IFilePersistence::QF_FILE));
	QCOMPARE(persistence.slave->loadCount, 0);
}


// The path of a folder (as the location of the system configuration gives it) is not taken for the file: the folder above it would be
// the private one, the file would be put next to it
void CPrivateFilePersistenceTest::FolderPathIsRefusedTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	QVERIFY(SetAccess(root.path(), A_OWNER_ONLY));
	const QString folderPath = root.filePath(QStringLiteral("Settings.xml"));

	SPersistence persistence(folderPath, false, ifile::IFileNameParam::PT_DIRECTORY);
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_FAILED);
	QVERIFY(QDir(root.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
}


// The data of the computer that the system or an administrator saves are for the system and the administrators only, not for the account
// that saves them: a service and the program of an administrator accept the files of each other. Another account keeps its access
void CPrivateFilePersistenceTest::AdministratorsTrustedSaveTest()
{
#ifndef Q_OS_WIN
	QSKIP("The access of the administrators is of Windows: on Unix the files belong to the account of the process");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString folderPath = root.filePath(QStringLiteral("Private"));
	const QString filePath = folderPath + QStringLiteral("/Secrets.xml");
	const QString systemSid = QStringLiteral("S-1-5-18");
	const QString administratorsSid = QStringLiteral("S-1-5-32-544");

	SPersistence persistence(filePath, true);
	CTextData data;
	data.text = "secret";
	QCOMPARE(persistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QVERIFY(IsOwnerOnly(folderPath));
	QVERIFY(IsOwnerOnly(filePath));

	const QString userSid = GetUserSidString();
	for (const QString& path : {folderPath, filePath}){
		const QStringList sids = GetAccessSidStrings(path);
		QVERIFY2(sids.contains(systemSid) && sids.contains(administratorsSid), qPrintable(path + QStringLiteral(": ") + sids.join(QLatin1Char(' '))));

		if (!IsProcessAdministrator()){
			QVERIFY2(sids.contains(userSid), qPrintable(path + QStringLiteral(": ") + sids.join(QLatin1Char(' '))));
		}
		else if (userSid != systemSid){
			QVERIFY2(!sids.contains(userSid), qPrintable(path + QStringLiteral(": ") + sids.join(QLatin1Char(' '))));
			QCOMPARE(GetOwnerSidString(path), administratorsSid);
		}
	}

	CTextData loaded;
	QCOMPARE(persistence.persistence.LoadFromFile(loaded), ifile::IFilePersistence::OS_OK);
	QCOMPARE(loaded.text, QByteArray("secret"));

	// Without it the account that saves is in the list
	const QString ownFilePath = root.filePath(QStringLiteral("Own/Secrets.xml"));
	SPersistence ownPersistence(ownFilePath);
	QCOMPARE(ownPersistence.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QVERIFY(GetAccessSidStrings(ownFilePath).contains(userSid));
#endif
}


// The missing folders above the private folder are not writable by the others whatever the umask is: with the umask 002 of the groups
// of one user they would be writable by the group and refused right after they are created
void CPrivateFilePersistenceTest::ParentFoldersIgnoreUmaskTest()
{
#ifdef Q_OS_WIN
	QSKIP("The umask is of Unix");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString parentPath = root.filePath(QStringLiteral("Parent"));
	const QString folderPath = parentPath + QStringLiteral("/Inner/Private");

	const mode_t previousUmask = ::umask(002);
	QString errorMessage;
	const bool isCreated = imtfile::CPrivateFilePersistenceComp::EnsurePrivateFolder(folderPath, errorMessage);
	::umask(previousUmask);

	QVERIFY2(isCreated, qPrintable(errorMessage));
	const QFileDevice::Permissions writePermissions = QFileDevice::WriteGroup | QFileDevice::WriteOther;
	QCOMPARE(QFile::permissions(parentPath) & writePermissions, QFileDevice::Permissions());
	QCOMPARE(QFile::permissions(parentPath + QStringLiteral("/Inner")) & writePermissions, QFileDevice::Permissions());
	QVERIFY(IsOwnerOnly(folderPath));
#endif
}


// A new folder does not take what its parent gives to the new folders (macOS: the inherited entries of the access list): the private
// folder would be open from the start and refused
void CPrivateFilePersistenceTest::NewFolderDropsInheritedAccessTest()
{
#ifndef Q_OS_MACOS
	QSKIP("The inherited access list of a new folder is of macOS: on Windows the new folder has its own protected list");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString parentPath = root.filePath(QStringLiteral("Shared"));
	QVERIFY(MakeFolder(parentPath, A_READABLE_BY_OTHERS));
	QCOMPARE(QProcess::execute(QStringLiteral("/bin/chmod"), {QStringLiteral("+a"), QStringLiteral("everyone allow list,search,read,file_inherit,directory_inherit"), parentPath}), 0);

	const QString folderPath = parentPath + QStringLiteral("/Inner/Private");
	QString errorMessage;
	QVERIFY2(imtfile::CPrivateFilePersistenceComp::EnsurePrivateFolder(folderPath, errorMessage), qPrintable(errorMessage));
	QVERIFY(IsOwnerOnly(folderPath));

	acl_t acl = ::acl_get_file(QFile::encodeName(parentPath + QStringLiteral("/Inner")).constData(), ACL_TYPE_EXTENDED);
	if (acl != nullptr){
		::acl_free(acl);

		QFAIL("The new folder above the private folder has an access list");
	}
#endif
}


// The object is stored into the file itself: no copy in the temporary folder of the system, no working file left
void CPrivateFilePersistenceTest::AutoPersistenceStoresInPlaceTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString folderPath = root.filePath(QStringLiteral("Private"));
	const QString fileName = QStringLiteral("Secrets-%1.xml").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
	const QString filePath = folderPath + QLatin1Char('/') + fileName;

	SAutoPersistence persistence(filePath, false);
	QVERIFY(QFileInfo::exists(filePath));
	QVERIFY(IsOwnerOnly(folderPath));
	QVERIFY(IsOwnerOnly(filePath));

	persistence.SetText("secret");
	QCOMPARE(ReadFile(filePath), QByteArray("secret"));
	QVERIFY(IsOwnerOnly(filePath));

	QVERIFY(!QFileInfo::exists(QDir::tempPath() + QLatin1Char('/') + fileName));
	QCOMPARE(QDir(folderPath).entryList(QDir::Files | QDir::Hidden), QStringList{fileName});
}


// Another program changes the file (it is replaced): the object takes the new data and does not store them back. The file replaced
// again is watched again
void CPrivateFilePersistenceTest::AutoPersistenceReloadTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	SPersistence otherProgram(filePath);
	CTextData data;
	data.text = "first";
	QCOMPARE(otherProgram.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);

	SAutoPersistence persistence(filePath, true);
	QCOMPARE(persistence.object->text, QByteArray("first"));
	QCOMPARE(persistence.slave->saveCount, 0);

	data.text = "second";
	QCOMPARE(otherProgram.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QTRY_COMPARE(persistence.object->text, QByteArray("second"));

	data.text = "third";
	QCOMPARE(otherProgram.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QTRY_COMPARE(persistence.object->text, QByteArray("third"));

	// The own save is not loaded again
	persistence.SetText("fourth");
	QCOMPARE(persistence.slave->saveCount, 1);
	QTest::qWait(200);
	QCOMPARE(persistence.object->text, QByteArray("fourth"));
	QCOMPARE(persistence.slave->saveCount, 1);
	QCOMPARE(ReadFile(filePath), QByteArray("fourth"));
}


// The change of the whole object (CF_ALL_DATA, as CopyFrom makes it) is stored as well. Only the change explicitly without undo is
// not stored
void CPrivateFilePersistenceTest::AutoPersistenceStoresWholeObjectChangeTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	SAutoPersistence persistence(filePath, false);

	persistence.SetText("whole", istd::IChangeable::GetAllChanges());
	QCOMPARE(ReadFile(filePath), QByteArray("whole"));

	persistence.SetText("temporary", istd::IChangeable::ChangeSet(istd::IChangeable::CF_NO_UNDO));
	QCOMPARE(ReadFile(filePath), QByteArray("whole"));
}


// The folder of the file does not exist on begin, the first change creates it: from now on the changes of another program are
// loaded
void CPrivateFilePersistenceTest::AutoPersistenceWatchesCreatedFolderTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	SAutoPersistence persistence(filePath, true, false);
	QVERIFY(!QFileInfo::exists(filePath));

	persistence.SetText("own");
	QCOMPARE(ReadFile(filePath), QByteArray("own"));

	SPersistence otherProgram(filePath);
	CTextData data;
	data.text = "other";
	QCOMPARE(otherProgram.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QTRY_COMPARE(persistence.object->text, QByteArray("other"));
}


// The folder of the file does not exist on begin and nothing is stored: the folder and the file created by another program are
// loaded, also when the folder is deleted and created again
void CPrivateFilePersistenceTest::AutoPersistenceWatchesFolderCreatedByOtherProgramTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString folderPath = root.filePath(QStringLiteral("Settings/Private"));
	const QString filePath = folderPath + QStringLiteral("/Secrets.xml");

	SAutoPersistence persistence(filePath, true, false);
	QVERIFY(!QFileInfo::exists(folderPath));

	SPersistence otherProgram(filePath);
	CTextData data;
	data.text = "other";
	QCOMPARE(otherProgram.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QTRY_COMPARE(persistence.object->text, QByteArray("other"));

	QVERIFY(QDir(folderPath).removeRecursively());
	QTest::qWait(500);

	data.text = "again";
	QCOMPARE(otherProgram.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QTRY_COMPARE(persistence.object->text, QByteArray("again"));
}


// Another program writes the file right after the own save, before the saver could read it back: its contents are loaded, they are
// not taken for the own ones
void CPrivateFilePersistenceTest::AutoPersistenceReloadsChangeAfterOwnSaveTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	SAutoPersistence persistence(filePath, true);
	persistence.interferedLoader->otherText = "other";
	persistence.SetText("own");

	QTRY_COMPARE(persistence.object->text, QByteArray("other"));
	QCOMPARE(ReadFile(filePath), QByteArray("other"));
}


// A special file (a FIFO) in place of the file: the persistence does not wait for a program that writes into it, neither on begin
// nor when the folder changes. The loader refuses it
void CPrivateFilePersistenceTest::AutoPersistenceIgnoresSpecialFileTest()
{
#ifdef Q_OS_WIN
	QSKIP("Windows has no special files in the folders");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString folderPath = root.filePath(QStringLiteral("Private"));
	QVERIFY(MakeFolder(folderPath, A_OWNER_ONLY));
	const QString filePath = folderPath + QStringLiteral("/Secrets.xml");
	const QByteArray nativeFilePath = QFile::encodeName(filePath);
	QCOMPARE(::mkfifo(nativeFilePath.constData(), 0600), 0);

	// If the persistence waited for a writer, one would come every 3 seconds: the test fails instead of hanging
	const qint64 writerDelay = 3000;
	std::atomic<bool> isFinished(false);
	std::thread writer([nativeFilePath, &isFinished](){
		QElapsedTimer writerTimer;
		writerTimer.start();
		while (!isFinished){
			std::this_thread::sleep_for(std::chrono::milliseconds(50));

			if (writerTimer.elapsed() >= writerDelay){
				const int fileHandle = ::open(nativeFilePath.constData(), O_WRONLY | O_NONBLOCK);
				if (fileHandle >= 0){
					::close(fileHandle);
				}

				writerTimer.restart();
			}
		}
	});

	QElapsedTimer timer;
	timer.start();

	bool isLoaded = true;
	{
		SAutoPersistence persistence(filePath, true, false);

		// The folder changes: the watcher looks at the file again
		WriteFile(folderPath + QStringLiteral("/Other.txt"), "other");
		QTest::qWait(500);

		isLoaded = !persistence.object->text.isEmpty();
	}

	const qint64 elapsed = timer.elapsed();
	isFinished = true;
	writer.join();

	QVERIFY(elapsed < writerDelay);
	QVERIFY(!isLoaded);
#endif
}


// A file without a digest (it cannot be read for it) is not taken for the own one, also before the first load or save: the loader is
// asked and tells why
void CPrivateFilePersistenceTest::AutoPersistenceLoadsFileWithoutDigestTest()
{
#ifdef Q_OS_WIN
	QSKIP("A file that its owner cannot read is made on Unix");
#else
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	QVERIFY(SetAccess(root.path(), A_OWNER_ONLY));
	const QString folderPath = root.filePath(QStringLiteral("Private"));
	QVERIFY(MakeFolder(folderPath, A_OWNER_ONLY));
	const QString filePath = folderPath + QStringLiteral("/Secrets.xml");

	SAutoPersistence persistence(filePath, true, false);
	QCOMPARE(persistence.slave->loadCount, 0);

	// Another program puts a file that cannot be read yet: it is made next to the folder, so that it appears at once
	const QString readyPath = root.filePath(QStringLiteral("Ready.xml"));
	QVERIFY(WriteFile(readyPath, "other"));
	QVERIFY(::chmod(QFile::encodeName(readyPath).constData(), 0) == 0);
	QVERIFY(QFile::rename(readyPath, filePath));

	QTRY_VERIFY_WITH_TIMEOUT(persistence.slave->loadCount > 0, 5000);
#endif
}


// Without the digests of the saves the object is still stored: only the own saves are loaded again
void CPrivateFilePersistenceTest::AutoPersistenceStoresWithoutDigestProviderTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	SIncompleteAutoPersistence persistence(filePath, false);
	{
		istd::CChangeNotifier notifier(&*persistence.object);
		persistence.object->text = "secret";
	}

	QCOMPARE(ReadFile(filePath), QByteArray("secret"));
}


// Only the reload needs the digests of the saves: without it the composition without them is not warned about
void CPrivateFilePersistenceTest::AutoPersistenceWarnsWithoutDigestProviderOnlyForReloadTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	{
		SIncompleteAutoPersistence persistence(filePath, false);
		QCOMPARE(persistence.log->problemCount.load(), 0);
	}

	{
		SIncompleteAutoPersistence persistence(filePath, true);
		QCOMPARE(persistence.log->problemCount.load(), 1);
	}
}


// A composition without the loader does not fail when another program changes the file: nothing is read or loaded
void CPrivateFilePersistenceTest::AutoPersistenceWithoutLoaderIgnoresChangesTest()
{
	QTemporaryDir root(GetTestRootTemplate());
	QVERIFY(root.isValid());
	const QString filePath = root.filePath(QStringLiteral("Private/Secrets.xml"));

	SPersistence otherProgram(filePath);
	CTextData data;
	data.text = "other";
	QCOMPARE(otherProgram.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);

	SIncompleteAutoPersistence persistence(filePath, true, false);

	// The complete automatic persistence of the same file tells when the change is noticed
	SAutoPersistence witness(filePath, true, false);

	data.text = "again";
	QCOMPARE(otherProgram.persistence.SaveToFile(data), ifile::IFilePersistence::OS_OK);
	QTRY_COMPARE(witness.object->text, QByteArray("again"));
	QTest::qWait(200);

	QVERIFY(persistence.object->text.isEmpty());
}


// The configuration folder of the application for the whole computer, not the one of the user and not a shared data folder
void CPrivateFilePersistenceTest::SystemConfigPathTest()
{
	const QString organizationName = QCoreApplication::organizationName();
	const QString applicationName = QCoreApplication::applicationName();

	const QString path = imtfile::CSystemConfigLocationComp::GetSystemConfigPath(QStringLiteral("TestCompany"), QStringLiteral("Test Application"));

	// The identity of the whole application is not changed: QStandardPaths and QSettings keep their folders
	QCOMPARE(QCoreApplication::organizationName(), organizationName);
	QCOMPARE(QCoreApplication::applicationName(), applicationName);

	const QString applicationPath = QStringLiteral("/TestCompany/Test Application");
	const QString userConfigPath = QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)) + applicationPath;
	const QString userDataPath = QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)) + applicationPath;

	QVERIFY(path != userConfigPath && path != userDataPath);
	QVERIFY(!path.contains(QStringLiteral("/Users/Public"), Qt::CaseInsensitive));
	QVERIFY(!path.contains(QStringLiteral("/Users/Shared")));
#if defined(Q_OS_WIN)
	// The folder is not always C:/ProgramData (another system drive, a moved folder): Windows tells it in the environment
	const QString programDataPath = QDir::cleanPath(QDir::fromNativeSeparators(qEnvironmentVariable("ProgramData")));
	QVERIFY(!programDataPath.isEmpty());
	QCOMPARE(path, programDataPath + QStringLiteral("/TestCompany/Test Application"));
#elif defined(Q_OS_MACOS)
	QCOMPARE(path, QStringLiteral("/Library/Application Support/TestCompany/Test Application"));
#else
	// The folder of services in kebab-case, the same in any environment of a session (XDG_CONFIG_DIRS is not used)
	qputenv("XDG_CONFIG_DIRS", "/etc/xdg/desktop:/etc/xdg");
	const QString servicePath = imtfile::CSystemConfigLocationComp::GetSystemConfigPath(QStringLiteral("TestCompany"), QStringLiteral(" Test  Application_Server "));
	qunsetenv("XDG_CONFIG_DIRS");

	QCOMPARE(path, QStringLiteral("/etc/testcompany/test-application"));
	QCOMPARE(servicePath, QStringLiteral("/etc/testcompany/test-application-server"));
#endif
}


I_ADD_TEST(CPrivateFilePersistenceTest);


