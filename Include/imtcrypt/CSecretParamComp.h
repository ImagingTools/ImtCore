// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/INameParam.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtcrypt/ISecretParam.h>
#include <imtcrypt/ISecretStore.h>


namespace imtcrypt
{


/**
	Text or name parameter whose value is a secret of an ISecretStore. It takes the place of a parameter that held
	a password or key in plain text (SMTP password, OIDC client secret, JWT key, database password), without a change
	of the component that reads it.

	- Reading gives the secret, kept in memory for CacheSeconds. A store that cannot be read gives the last value read,
	  or an empty text if there is none: never a default.
	- Setting the value writes it to the store.
	- Serialization never writes the secret (an empty text under the tag of the replaced parameter). A value read from
	  an old settings file is moved to the store if MigrateLegacyValue is set; the file holds it until it is saved again.
	- With GeneratedLength > 0 a missing secret is created from that many random bytes (for keys, not passwords).
	- Without a SecretStore it is an ordinary parameter: the value is kept in memory and serialized, so a composition
	  can use it in place of a text or name parameter and a product decides by wiring the store.

	\ingroup Cryptography
*/
class CSecretParamComp:
			public ilog::CLoggerComponentBase,
			virtual public iprm::ITextParam,
			virtual public iprm::INameParam,
			virtual public ISecretParam
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSecretParamComp);
		I_REGISTER_INTERFACE(iprm::ITextParam);
		I_REGISTER_INTERFACE(iprm::INameParam);
		I_REGISTER_INTERFACE(ISecretParam);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_ASSIGN(m_secretStoreCompPtr, "SecretStore", "Store that keeps the secret; without it the value is kept and serialized like an ordinary parameter", false, "SecretStore");
		I_ASSIGN(m_secretNameAttrPtr, "SecretName", "Name of the secret in the store, e.g. smtp/password", true, "");
		I_ASSIGN(m_archiveTagIdAttrPtr, "ArchiveTagId", "Tag of the replaced parameter in settings files: Text (text parameter) or Name (name parameter, UUID)", true, "Text");
		I_ASSIGN(m_migrateLegacyValueAttrPtr, "MigrateLegacyValue", "Move a value read from an old settings file to the store", true, true);
		I_ASSIGN(m_generatedLengthAttrPtr, "GeneratedLength", "Bytes of a random secret created when there is none; 0: never created", true, 0);
		I_ASSIGN(m_cacheSecondsAttrPtr, "CacheSeconds", "How long a read secret is kept in memory before the store is read again", true, 60);
	I_END_COMPONENT;

	// reimplemented (iprm::ITextParam)
	virtual QString GetText() const override;
	virtual void SetText(const QString& text) override;
	virtual bool IsReadOnly() const override;

	// reimplemented (iprm::INameParam)
	virtual const QString& GetName() const override;
	virtual void SetName(const QString& name) override;
	virtual bool IsNameFixed() const override;

	// reimplemented (imtcrypt::ISecretParam)
	virtual QByteArray GetSecretName() const override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual int GetSupportedOperations() const override;
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	/// A plain text parameter with the value, e.g. for the copy a settings page edits
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool IsEqual(const istd::IChangeable& object) const override;

protected:
	/// Time used for the cache; tests replace it
	virtual QDateTime GetCurrentDateTime() const;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

private:
	/// Needs m_mutex
	void UpdateCache() const;
	bool StoreValue(const QString& value);

	I_REF(ISecretStore, m_secretStoreCompPtr);
	I_ATTR(QByteArray, m_secretNameAttrPtr);
	I_ATTR(QByteArray, m_archiveTagIdAttrPtr);
	I_ATTR(bool, m_migrateLegacyValueAttrPtr);
	I_ATTR(int, m_generatedLengthAttrPtr);
	I_ATTR(int, m_cacheSecondsAttrPtr);

	mutable QMutex m_mutex;
	mutable QString m_cachedValue;
	mutable QDateTime m_cacheTime;
	mutable bool m_isCached = false;
	/// Value without a store
	mutable QString m_plainValue;
};


} // namespace imtcrypt


