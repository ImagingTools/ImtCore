// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CPkcs11KeyWrapperComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QFile>
#include <QtCore/QMap>
#include <QtCore/QVector>

// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/rand.h>


namespace imtcrypt
{


namespace
{


// The few Cryptoki (PKCS#11 2.40) definitions used here. Structures are packed to 1 byte on Windows, as the
// standard demands there.
#if defined(_WIN32)
#pragma pack(push, imtcrypt_cryptoki, 1)
#endif

typedef unsigned long CkUlong;
typedef CkUlong CkRv;
typedef unsigned char CkBbool;

struct CkAttribute
{
	CkUlong type;
	void* pValue;
	CkUlong ulValueLen;
};

struct CkMechanism
{
	CkUlong mechanism;
	void* pParameter;
	CkUlong ulParameterLen;
};

struct CkGcmParams
{
	unsigned char* pIv;
	CkUlong ulIvLen;
	CkUlong ulIvBits;
	unsigned char* pAAD;
	CkUlong ulAADLen;
	CkUlong ulTagBits;
};

struct CkInitializeArgs
{
	void* createMutex;
	void* destroyMutex;
	void* lockMutex;
	void* unlockMutex;
	CkUlong flags;
	void* pReserved;
};

#if defined(_WIN32)
#pragma pack(pop, imtcrypt_cryptoki)
#endif

const CkRv CKR_OK = 0x0;
const CkRv CKR_USER_ALREADY_LOGGED_IN = 0x100;
const CkRv CKR_CRYPTOKI_ALREADY_INITIALIZED = 0x191;
const CkRv CKR_SESSION_CLOSED = 0xB0;
const CkRv CKR_SESSION_HANDLE_INVALID = 0xB3;
const CkRv CKR_DEVICE_REMOVED = 0x32;
const CkRv CKR_TOKEN_NOT_PRESENT = 0xE0;
const CkUlong CKF_RW_SESSION = 0x2;
const CkUlong CKF_SERIAL_SESSION = 0x4;
const CkUlong CKF_OS_LOCKING_OK = 0x2;
const CkUlong CKU_USER = 1;
const CkUlong CKO_SECRET_KEY = 4;
const CkUlong CKK_AES = 0x1F;
const CkUlong CKA_CLASS = 0x0;
const CkUlong CKA_TOKEN = 0x1;
const CkUlong CKA_PRIVATE = 0x2;
const CkUlong CKA_LABEL = 0x3;
const CkUlong CKA_KEY_TYPE = 0x100;
const CkUlong CKA_ID = 0x102;
const CkUlong CKA_SENSITIVE = 0x103;
const CkUlong CKA_ENCRYPT = 0x104;
const CkUlong CKA_DECRYPT = 0x105;
const CkUlong CKA_VALUE_LEN = 0x161;
const CkUlong CKA_EXTRACTABLE = 0x162;
const CkUlong CKM_AES_KEY_GEN = 0x1080;
const CkUlong CKM_AES_GCM = 0x1087;

// CK_TOKEN_INFO starts with label[32], manufacturerID[32], model[16], serialNumber[16]; the rest is not read
const int s_tokenInfoLabelOffset = 0;
const int s_tokenInfoSerialOffset = 80;
const int s_tokenInfoBufferSize = 1024;

const unsigned char s_formatVersion = 2;
const int s_ivSize = 12;
const int s_tagSize = 16;


void Wipe(QByteArray& data)
{
	if (!data.isEmpty()){
		OPENSSL_cleanse(data.data(), size_t(data.size()));
	}

	data.clear();
}


QByteArray GetWrapContext(const QByteArray& context)
{
	return QByteArrayLiteral("imtcore-wrap/v1/") + context;
}


bool IsSessionLost(CkRv rv)
{
	return rv == CKR_SESSION_CLOSED || rv == CKR_SESSION_HANDLE_INVALID || rv == CKR_DEVICE_REMOVED || rv == CKR_TOKEN_NOT_PRESENT;
}


// Cryptoki is initialized once per process and module; the last user finalizes it
QMutex s_moduleUsersMutex;
QMap<QString, int> s_moduleUsers;


} // namespace


struct CPkcs11KeyWrapperComp::Functions
{
	typedef CkRv (*Initialize)(void*);
	typedef CkRv (*Finalize)(void*);
	typedef CkRv (*GetSlotList)(CkBbool, CkUlong*, CkUlong*);
	typedef CkRv (*GetTokenInfo)(CkUlong, void*);
	typedef CkRv (*OpenSession)(CkUlong, CkUlong, void*, void*, CkUlong*);
	typedef CkRv (*CloseSession)(CkUlong);
	typedef CkRv (*Login)(CkUlong, CkUlong, unsigned char*, CkUlong);
	typedef CkRv (*FindObjectsInit)(CkUlong, CkAttribute*, CkUlong);
	typedef CkRv (*FindObjects)(CkUlong, CkUlong*, CkUlong, CkUlong*);
	typedef CkRv (*FindObjectsFinal)(CkUlong);
	typedef CkRv (*GenerateKey)(CkUlong, CkMechanism*, CkAttribute*, CkUlong, CkUlong*);
	typedef CkRv (*CryptInit)(CkUlong, CkMechanism*, CkUlong);
	typedef CkRv (*Crypt)(CkUlong, unsigned char*, CkUlong, unsigned char*, CkUlong*);
	typedef CkRv (*AttributeValue)(CkUlong, CkUlong, CkAttribute*, CkUlong);
	typedef CkRv (*DestroyObject)(CkUlong, CkUlong);

	Initialize initialize = nullptr;
	Finalize finalize = nullptr;
	GetSlotList getSlotList = nullptr;
	GetTokenInfo getTokenInfo = nullptr;
	OpenSession openSession = nullptr;
	CloseSession closeSession = nullptr;
	Login login = nullptr;
	FindObjectsInit findObjectsInit = nullptr;
	FindObjects findObjects = nullptr;
	FindObjectsFinal findObjectsFinal = nullptr;
	GenerateKey generateKey = nullptr;
	CryptInit encryptInit = nullptr;
	Crypt encrypt = nullptr;
	CryptInit decryptInit = nullptr;
	Crypt decrypt = nullptr;
	AttributeValue getAttributeValue = nullptr;
	AttributeValue setAttributeValue = nullptr;
	DestroyObject destroyObject = nullptr;
};


CPkcs11KeyWrapperComp::CPkcs11KeyWrapperComp()
	:m_functionsPtr(nullptr),
	m_isInitialized(false),
	m_session(0),
	m_isSessionOpen(false)
{
}


// reimplemented (IKeyWrapper)

IKeyWrapper::KeyState CPkcs11KeyWrapperComp::GetKeyState(QString* errorMessagePtr) const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	KeyState retVal = KS_FAILED;
	if (EnsureSession(errorMessage)){
		bool isFound = false;
		FindKey(*m_keyLabelAttrPtr, errorMessage, &isFound);
		if (errorMessage.isEmpty()){
			retVal = isFound ? KS_AVAILABLE : KS_MISSING;
		}
	}

	if (errorMessagePtr != nullptr){
		*errorMessagePtr = errorMessage;
	}

	return retVal;
}


bool CPkcs11KeyWrapperComp::CreateKey(QString& errorMessage)
{
	// Errors are found by a non-empty message below
	errorMessage.clear();

	QMutexLocker locker(&m_mutex);

	if (!EnsureSession(errorMessage)){
		return false;
	}

	bool isFound = false;
	FindKey(*m_keyLabelAttrPtr, errorMessage, &isFound);
	if (!errorMessage.isEmpty()){
		return false;
	}

	if (isFound){
		errorMessage = QStringLiteral("The token holds a key '%1' already").arg(QString::fromUtf8(*m_keyLabelAttrPtr));

		return false;
	}

	if (!GenerateKey(*m_keyLabelAttrPtr, errorMessage)){
		return false;
	}

	locker.unlock();
	SendInfoMessage(0, QStringLiteral("A new master key '%1' was created in the token '%2'").arg(QString::fromUtf8(*m_keyLabelAttrPtr), *m_tokenLabelAttrPtr), "CPkcs11KeyWrapperComp");

	return true;
}


QByteArray CPkcs11KeyWrapperComp::GetKeyId() const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	if (!EnsureSession(errorMessage)){
		return QByteArray();
	}

	bool isFound = false;
	const CkUlong keyHandle = FindKey(*m_keyLabelAttrPtr, errorMessage, &isFound);

	return isFound ? CalculateKeyId(keyHandle) : QByteArray();
}


bool CPkcs11KeyWrapperComp::WrapKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	bool isFound = false;
	const CkUlong keyHandle = EnsureSession(errorMessage) ? FindKey(*m_keyLabelAttrPtr, errorMessage, &isFound) : 0;

	return isFound && Encrypt(keyHandle, key, context, wrappedKey);
}


bool CPkcs11KeyWrapperComp::UnwrapKey(const QByteArray& wrappedKey, const QByteArray& context, QByteArray& key) const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	bool isFound = false;
	const CkUlong keyHandle = EnsureSession(errorMessage) ? FindKey(*m_keyLabelAttrPtr, errorMessage, &isFound) : 0;

	return isFound && Decrypt(keyHandle, wrappedKey, context, key);
}


QString CPkcs11KeyWrapperComp::GetProtectionName() const
{
	return QStringLiteral("PKCS#11 token '%1'").arg(*m_tokenLabelAttrPtr);
}


bool CPkcs11KeyWrapperComp::ExportKey(QByteArray& /*key*/, QString& errorMessage) const
{
	errorMessage = QStringLiteral("The key never leaves the token; back up the token with its own means");

	return false;
}


bool CPkcs11KeyWrapperComp::ImportKey(const QByteArray& /*key*/, QString& errorMessage)
{
	errorMessage = QStringLiteral("A key is not imported into the token; restore the token with its own means");

	return false;
}


bool CPkcs11KeyWrapperComp::CreatePendingKey(QByteArray& pendingKeyId, QString& errorMessage)
{
	// Errors are found by a non-empty message below
	errorMessage.clear();

	QMutexLocker locker(&m_mutex);

	if (!EnsureSession(errorMessage)){
		return false;
	}

	bool isFound = false;
	FindKey(*m_keyLabelAttrPtr, errorMessage, &isFound);
	if (!isFound){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("There is no master key to rotate");
		}

		return false;
	}

	// A pending key of an interrupted rotation is of no use: it never wrapped a stored key
	bool isPendingFound = false;
	const CkUlong oldPendingHandle = FindKey(GetPendingLabel(), errorMessage, &isPendingFound);
	if (isPendingFound){
		m_functionsPtr->destroyObject(m_session, oldPendingHandle);
	}

	if (!errorMessage.isEmpty() || !GenerateKey(GetPendingLabel(), errorMessage)){
		return false;
	}

	const CkUlong pendingHandle = FindKey(GetPendingLabel(), errorMessage, &isPendingFound);
	if (!isPendingFound){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("The new key cannot be found in the token");
		}

		return false;
	}

	pendingKeyId = CalculateKeyId(pendingHandle);

	return true;
}


bool CPkcs11KeyWrapperComp::WrapKeyWithPendingKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	bool isFound = false;
	const CkUlong keyHandle = EnsureSession(errorMessage) ? FindKey(GetPendingLabel(), errorMessage, &isFound) : 0;

	return isFound && Encrypt(keyHandle, key, context, wrappedKey);
}


bool CPkcs11KeyWrapperComp::CommitPendingKey(QString& errorMessage)
{
	// Errors are found by a non-empty message below
	errorMessage.clear();

	QMutexLocker locker(&m_mutex);

	if (!EnsureSession(errorMessage)){
		return false;
	}

	bool isCurrentFound = false;
	bool isPendingFound = false;
	const CkUlong currentHandle = FindKey(*m_keyLabelAttrPtr, errorMessage, &isCurrentFound);
	const CkUlong pendingHandle = FindKey(GetPendingLabel(), errorMessage, &isPendingFound);
	if (!isCurrentFound || !isPendingFound){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("The current or the new key is missing in the token");
		}

		return false;
	}

	// The old key is kept under another label, so the token can still decrypt old backups of the store
	const QByteArray retiredLabel = *m_keyLabelAttrPtr + ".retired." + CalculateKeyId(currentHandle);
	if (!SetLabel(currentHandle, retiredLabel)){
		errorMessage = QStringLiteral("The label of the old key cannot be changed");

		return false;
	}

	if (!SetLabel(pendingHandle, *m_keyLabelAttrPtr)){
		SetLabel(currentHandle, *m_keyLabelAttrPtr);
		errorMessage = QStringLiteral("The label of the new key cannot be changed");

		return false;
	}

	return true;
}


void CPkcs11KeyWrapperComp::DiscardPendingKey()
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	if (!EnsureSession(errorMessage)){
		return;
	}

	// Without a current key the pending one is the only key that can be current: a stopped commit
	bool isCurrentFound = false;
	FindKey(*m_keyLabelAttrPtr, errorMessage, &isCurrentFound);
	if (!isCurrentFound){
		return;
	}

	bool isFound = false;
	const CkUlong pendingHandle = FindKey(GetPendingLabel(), errorMessage, &isFound);
	if (isFound){
		m_functionsPtr->destroyObject(m_session, pendingHandle);
	}
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CPkcs11KeyWrapperComp::OnComponentDestroyed()
{
	{
		QMutexLocker locker(&m_mutex);

		CloseSession();
		if (m_functionsPtr != nullptr){
			if (m_isInitialized){
				QMutexLocker usersLocker(&s_moduleUsersMutex);
				const QString modulePath = m_library.fileName();
				if (--s_moduleUsers[modulePath] <= 0){
					s_moduleUsers.remove(modulePath);
					m_functionsPtr->finalize(nullptr);
				}
			}

			delete m_functionsPtr;
			m_functionsPtr = nullptr;
		}

		// The module stays loaded: many modules cannot be loaded again after an unload in one process
		m_isInitialized = false;
	}

	BaseClass::OnComponentDestroyed();
}


// private methods

bool CPkcs11KeyWrapperComp::EnsureSession(QString& errorMessage) const
{
	if (m_isSessionOpen){
		return true;
	}

	if (m_functionsPtr == nullptr){
		m_library.setFileName(*m_modulePathAttrPtr);
		m_library.setLoadHints(QLibrary::PreventUnloadHint);
		if (!m_library.load()){
			errorMessage = QStringLiteral("The PKCS#11 module '%1' cannot be loaded: %2").arg(*m_modulePathAttrPtr, m_library.errorString());

			return false;
		}

		Functions* functionsPtr = new Functions;
		functionsPtr->initialize = reinterpret_cast<Functions::Initialize>(m_library.resolve("C_Initialize"));
		functionsPtr->finalize = reinterpret_cast<Functions::Finalize>(m_library.resolve("C_Finalize"));
		functionsPtr->getSlotList = reinterpret_cast<Functions::GetSlotList>(m_library.resolve("C_GetSlotList"));
		functionsPtr->getTokenInfo = reinterpret_cast<Functions::GetTokenInfo>(m_library.resolve("C_GetTokenInfo"));
		functionsPtr->openSession = reinterpret_cast<Functions::OpenSession>(m_library.resolve("C_OpenSession"));
		functionsPtr->closeSession = reinterpret_cast<Functions::CloseSession>(m_library.resolve("C_CloseSession"));
		functionsPtr->login = reinterpret_cast<Functions::Login>(m_library.resolve("C_Login"));
		functionsPtr->findObjectsInit = reinterpret_cast<Functions::FindObjectsInit>(m_library.resolve("C_FindObjectsInit"));
		functionsPtr->findObjects = reinterpret_cast<Functions::FindObjects>(m_library.resolve("C_FindObjects"));
		functionsPtr->findObjectsFinal = reinterpret_cast<Functions::FindObjectsFinal>(m_library.resolve("C_FindObjectsFinal"));
		functionsPtr->generateKey = reinterpret_cast<Functions::GenerateKey>(m_library.resolve("C_GenerateKey"));
		functionsPtr->encryptInit = reinterpret_cast<Functions::CryptInit>(m_library.resolve("C_EncryptInit"));
		functionsPtr->encrypt = reinterpret_cast<Functions::Crypt>(m_library.resolve("C_Encrypt"));
		functionsPtr->decryptInit = reinterpret_cast<Functions::CryptInit>(m_library.resolve("C_DecryptInit"));
		functionsPtr->decrypt = reinterpret_cast<Functions::Crypt>(m_library.resolve("C_Decrypt"));
		functionsPtr->getAttributeValue = reinterpret_cast<Functions::AttributeValue>(m_library.resolve("C_GetAttributeValue"));
		functionsPtr->setAttributeValue = reinterpret_cast<Functions::AttributeValue>(m_library.resolve("C_SetAttributeValue"));
		functionsPtr->destroyObject = reinterpret_cast<Functions::DestroyObject>(m_library.resolve("C_DestroyObject"));

		const bool isComplete =
					functionsPtr->initialize && functionsPtr->finalize && functionsPtr->getSlotList && functionsPtr->getTokenInfo &&
					functionsPtr->openSession && functionsPtr->closeSession && functionsPtr->login && functionsPtr->findObjectsInit &&
					functionsPtr->findObjects && functionsPtr->findObjectsFinal && functionsPtr->generateKey && functionsPtr->encryptInit &&
					functionsPtr->encrypt && functionsPtr->decryptInit && functionsPtr->decrypt && functionsPtr->getAttributeValue &&
					functionsPtr->setAttributeValue && functionsPtr->destroyObject;
		if (!isComplete){
			delete functionsPtr;
			errorMessage = QStringLiteral("'%1' is no complete PKCS#11 module").arg(*m_modulePathAttrPtr);

			return false;
		}

		m_functionsPtr = functionsPtr;
	}

	if (!m_isInitialized){
		QMutexLocker usersLocker(&s_moduleUsersMutex);
		const QString modulePath = m_library.fileName();
		if (s_moduleUsers.value(modulePath) == 0){
			CkInitializeArgs args = {};
			args.flags = CKF_OS_LOCKING_OK;
			const CkRv rv = m_functionsPtr->initialize(&args);
			// Already initialized by other code of the process: used, never finalized by us
			if (rv != CKR_OK && rv != CKR_CRYPTOKI_ALREADY_INITIALIZED){
				errorMessage = QStringLiteral("The PKCS#11 module cannot be initialized (0x%1)").arg(rv, 0, 16);

				return false;
			}

			if (rv == CKR_CRYPTOKI_ALREADY_INITIALIZED){
				// Counted from 1, so the last of our users does not finalize it
				s_moduleUsers[modulePath] = 1;
			}
		}

		++s_moduleUsers[modulePath];
		m_isInitialized = true;
	}

	CkUlong slotCount = 0;
	if (m_functionsPtr->getSlotList(1, nullptr, &slotCount) != CKR_OK){
		errorMessage = QStringLiteral("The slots of the PKCS#11 module cannot be listed");

		return false;
	}

	QVector<CkUlong> slotList(static_cast<int>(slotCount), 0);
	if (slotCount > 0 && m_functionsPtr->getSlotList(1, slotList.data(), &slotCount) != CKR_OK){
		errorMessage = QStringLiteral("The slots of the PKCS#11 module cannot be listed");

		return false;
	}

	bool isTokenFound = false;
	CkUlong slot = 0;
	for (int i = 0; i < int(slotCount); ++i){
		QByteArray tokenInfo(s_tokenInfoBufferSize, '\0');
		if (m_functionsPtr->getTokenInfo(slotList[i], tokenInfo.data()) != CKR_OK){
			continue;
		}

		const QString label = QString::fromUtf8(tokenInfo.mid(s_tokenInfoLabelOffset, 32)).trimmed();
		if (label == *m_tokenLabelAttrPtr){
			if (isTokenFound){
				errorMessage = QStringLiteral("More than one token is labeled '%1'").arg(label);

				return false;
			}

			isTokenFound = true;
			slot = slotList[i];
			m_tokenSerial = tokenInfo.mid(s_tokenInfoSerialOffset, 16).trimmed();
		}
	}

	if (!isTokenFound){
		errorMessage = QStringLiteral("There is no token labeled '%1'").arg(*m_tokenLabelAttrPtr);

		return false;
	}

	CkUlong session = 0;
	CkRv rv = m_functionsPtr->openSession(slot, CKF_SERIAL_SESSION | CKF_RW_SESSION, nullptr, nullptr, &session);
	if (rv != CKR_OK){
		errorMessage = QStringLiteral("No session with the token '%1' (0x%2)").arg(*m_tokenLabelAttrPtr).arg(rv, 0, 16);

		return false;
	}

	QByteArray pin = ReadPin(errorMessage);
	if (pin.isEmpty()){
		m_functionsPtr->closeSession(session);

		return false;
	}

	rv = m_functionsPtr->login(session, CKU_USER, reinterpret_cast<unsigned char*>(pin.data()), CkUlong(pin.size()));
	Wipe(pin);
	if (rv != CKR_OK && rv != CKR_USER_ALREADY_LOGGED_IN){
		m_functionsPtr->closeSession(session);
		errorMessage = QStringLiteral("The token '%1' refused the PIN (0x%2)").arg(*m_tokenLabelAttrPtr).arg(rv, 0, 16);

		return false;
	}

	m_session = session;
	m_isSessionOpen = true;

	FinishInterruptedCommit();

	return true;
}


void CPkcs11KeyWrapperComp::FinishInterruptedCommit() const
{
	// CommitPendingKey() relabels the current key first and the new one second. Stopped in between, only the new key
	// is left; the journal of the store is made with it. A pending key exists only while a current one does, so this
	// state has no other cause.
	QString errorMessage;
	bool isCurrentFound = false;
	FindKey(*m_keyLabelAttrPtr, errorMessage, &isCurrentFound);
	if (!errorMessage.isEmpty() || isCurrentFound){
		return;
	}

	bool isPendingFound = false;
	const CkUlong pendingHandle = FindKey(GetPendingLabel(), errorMessage, &isPendingFound);
	if (errorMessage.isEmpty() && isPendingFound){
		SetLabel(pendingHandle, *m_keyLabelAttrPtr);
	}
}


void CPkcs11KeyWrapperComp::CloseSession() const
{
	if (m_isSessionOpen && m_functionsPtr != nullptr){
		m_functionsPtr->closeSession(m_session);
	}

	m_isSessionOpen = false;
	m_session = 0;
}


unsigned long CPkcs11KeyWrapperComp::FindKey(const QByteArray& label, QString& errorMessage, bool* isFoundPtr) const
{
	*isFoundPtr = false;

	CkUlong keyClass = CKO_SECRET_KEY;
	QByteArray labelData = label;
	CkAttribute findTemplate[] = {
		{CKA_CLASS, &keyClass, sizeof(keyClass)},
		{CKA_LABEL, labelData.data(), CkUlong(labelData.size())}
	};

	CkRv rv = m_functionsPtr->findObjectsInit(m_session, findTemplate, 2);
	if (rv != CKR_OK){
		if (IsSessionLost(rv)){
			CloseSession();
		}

		errorMessage = QStringLiteral("The keys of the token cannot be searched (0x%1)").arg(rv, 0, 16);

		return 0;
	}

	CkUlong handles[2] = {0, 0};
	CkUlong count = 0;
	rv = m_functionsPtr->findObjects(m_session, handles, 2, &count);
	m_functionsPtr->findObjectsFinal(m_session);
	if (rv != CKR_OK){
		if (IsSessionLost(rv)){
			CloseSession();
		}

		errorMessage = QStringLiteral("The keys of the token cannot be searched (0x%1)").arg(rv, 0, 16);

		return 0;
	}

	if (count > 1){
		// Which one wrapped the stored keys cannot be known
		errorMessage = QStringLiteral("The token holds more than one key labeled '%1'").arg(QString::fromUtf8(label));

		return 0;
	}

	*isFoundPtr = count == 1;

	return count == 1 ? handles[0] : 0;
}


bool CPkcs11KeyWrapperComp::GenerateKey(const QByteArray& label, QString& errorMessage) const
{
	QByteArray id(16, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(id.data()), id.size()) != 1){
		errorMessage = QStringLiteral("No random bytes for the ID of a key");

		return false;
	}

	CkUlong keyClass = CKO_SECRET_KEY;
	CkUlong keyType = CKK_AES;
	CkUlong valueLength = 32;
	CkBbool yes = 1;
	CkBbool no = 0;
	QByteArray labelData = label;
	CkAttribute keyTemplate[] = {
		{CKA_CLASS, &keyClass, sizeof(keyClass)},
		{CKA_KEY_TYPE, &keyType, sizeof(keyType)},
		{CKA_VALUE_LEN, &valueLength, sizeof(valueLength)},
		{CKA_TOKEN, &yes, sizeof(yes)},
		{CKA_PRIVATE, &yes, sizeof(yes)},
		{CKA_SENSITIVE, &yes, sizeof(yes)},
		{CKA_EXTRACTABLE, &no, sizeof(no)},
		{CKA_ENCRYPT, &yes, sizeof(yes)},
		{CKA_DECRYPT, &yes, sizeof(yes)},
		{CKA_LABEL, labelData.data(), CkUlong(labelData.size())},
		{CKA_ID, id.data(), CkUlong(id.size())}
	};

	CkMechanism mechanism = {CKM_AES_KEY_GEN, nullptr, 0};
	CkUlong keyHandle = 0;
	const CkRv rv = m_functionsPtr->generateKey(m_session, &mechanism, keyTemplate, sizeof(keyTemplate) / sizeof(keyTemplate[0]), &keyHandle);
	if (rv != CKR_OK){
		if (IsSessionLost(rv)){
			CloseSession();
		}

		errorMessage = QStringLiteral("The token cannot create an AES key (0x%1)").arg(rv, 0, 16);

		return false;
	}

	return true;
}


QByteArray CPkcs11KeyWrapperComp::CalculateKeyId(unsigned long keyHandle) const
{
	QByteArray id(64, '\0');
	CkAttribute attribute = {CKA_ID, id.data(), CkUlong(id.size())};
	if (m_functionsPtr->getAttributeValue(m_session, keyHandle, &attribute, 1) == CKR_OK && attribute.ulValueLen <= CkUlong(id.size())){
		id.resize(int(attribute.ulValueLen));
	}
	else{
		id.clear();
	}

	// A key made outside without an ID is known by its label
	const QByteArray name = id.isEmpty() ? *m_keyLabelAttrPtr : id;
	const QByteArray hash = QCryptographicHash::hash(QByteArrayLiteral("pkcs11/") + m_tokenSerial + '/' + name, QCryptographicHash::Sha256);

	return hash.left(8).toHex();
}


bool CPkcs11KeyWrapperComp::Encrypt(unsigned long keyHandle, const QByteArray& plain, const QByteArray& context, QByteArray& result) const
{
	QByteArray iv(s_ivSize, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(iv.data()), s_ivSize) != 1){
		return false;
	}

	QByteArray aad = GetWrapContext(context);
	CkGcmParams params = {
		reinterpret_cast<unsigned char*>(iv.data()), CkUlong(s_ivSize), CkUlong(s_ivSize * 8),
		reinterpret_cast<unsigned char*>(aad.data()), CkUlong(aad.size()), CkUlong(s_tagSize * 8)
	};
	CkMechanism mechanism = {CKM_AES_GCM, &params, sizeof(params)};

	CkRv rv = m_functionsPtr->encryptInit(m_session, &mechanism, keyHandle);
	if (rv != CKR_OK){
		if (IsSessionLost(rv)){
			CloseSession();
		}

		return false;
	}

	QByteArray input = plain;
	QByteArray output(plain.size() + s_tagSize, '\0');
	CkUlong outputSize = CkUlong(output.size());
	rv = m_functionsPtr->encrypt(m_session, reinterpret_cast<unsigned char*>(input.data()), CkUlong(input.size()), reinterpret_cast<unsigned char*>(output.data()), &outputSize);
	Wipe(input);
	if (rv != CKR_OK || outputSize != CkUlong(plain.size() + s_tagSize)){
		return false;
	}

	result = QByteArray(1, char(s_formatVersion)) + iv + output;

	return true;
}


bool CPkcs11KeyWrapperComp::Decrypt(unsigned long keyHandle, const QByteArray& data, const QByteArray& context, QByteArray& plain) const
{
	if (data.size() < 1 + s_ivSize + s_tagSize || quint8(data.at(0)) != s_formatVersion){
		return false;
	}

	QByteArray iv = data.mid(1, s_ivSize);
	QByteArray input = data.mid(1 + s_ivSize);
	QByteArray aad = GetWrapContext(context);
	CkGcmParams params = {
		reinterpret_cast<unsigned char*>(iv.data()), CkUlong(s_ivSize), CkUlong(s_ivSize * 8),
		reinterpret_cast<unsigned char*>(aad.data()), CkUlong(aad.size()), CkUlong(s_tagSize * 8)
	};
	CkMechanism mechanism = {CKM_AES_GCM, &params, sizeof(params)};

	CkRv rv = m_functionsPtr->decryptInit(m_session, &mechanism, keyHandle);
	if (rv != CKR_OK){
		if (IsSessionLost(rv)){
			CloseSession();
		}

		return false;
	}

	QByteArray output(input.size(), '\0');
	CkUlong outputSize = CkUlong(output.size());
	rv = m_functionsPtr->decrypt(m_session, reinterpret_cast<unsigned char*>(input.data()), CkUlong(input.size()), reinterpret_cast<unsigned char*>(output.data()), &outputSize);
	if (rv != CKR_OK || outputSize != CkUlong(input.size() - s_tagSize)){
		Wipe(output);

		return false;
	}

	output.resize(int(outputSize));
	plain = output;
	Wipe(output);

	return true;
}


bool CPkcs11KeyWrapperComp::SetLabel(unsigned long keyHandle, const QByteArray& label) const
{
	QByteArray labelData = label;
	CkAttribute attribute = {CKA_LABEL, labelData.data(), CkUlong(labelData.size())};
	const CkRv rv = m_functionsPtr->setAttributeValue(m_session, keyHandle, &attribute, 1);
	if (IsSessionLost(rv)){
		CloseSession();
	}

	return rv == CKR_OK;
}


QByteArray CPkcs11KeyWrapperComp::ReadPin(QString& errorMessage) const
{
	QString filePath = *m_pinFilePathAttrPtr;
	filePath.replace(QStringLiteral("$CREDENTIALS_DIRECTORY"), QString::fromLocal8Bit(qgetenv("CREDENTIALS_DIRECTORY")));

	QFile file(filePath);
	if (filePath.isEmpty() || !file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("The PIN of the token cannot be read from '%1'").arg(filePath);

		return QByteArray();
	}

	QByteArray content = file.read(1024);
	file.close();

	int length = content.indexOf('\n');
	if (length < 0){
		length = content.size();
	}

	if (length > 0 && content.at(length - 1) == '\r'){
		--length;
	}

	QByteArray pin = content.left(length);
	Wipe(content);
	if (pin.isEmpty()){
		errorMessage = QStringLiteral("The PIN file '%1' is empty").arg(filePath);
	}

	return pin;
}


QByteArray CPkcs11KeyWrapperComp::GetPendingLabel() const
{
	return *m_keyLabelAttrPtr + ".pending";
}


} // namespace imtcrypt


