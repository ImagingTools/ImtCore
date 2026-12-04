// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CDatabaseAccessSettingsComp.h>


// ACF includes
#include <istd/CChangeNotifier.h>


namespace imtdb
{


// reimplemented (icomp::CComponentBase)

void CDatabaseAccessSettingsComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	BaseClass2::SetDatabaseName(*m_dbNameAttrPtr);
	BaseClass2::SetDatabasePath(*m_dbPathAttrPtr);
	BaseClass2::SetUserName(*m_userNameAttrPtr);
	BaseClass2::SetHost(*m_hostNameAttrPtr);
	BaseClass2::SetPort(*m_portAttrPtr);

	if (*m_useSslAttrPtr){
		BaseClass2::SetConnectionFlags(BaseClass2::GetConnectionFlags() | COF_SSL);
	}

	if (m_passwordParamCompPtr.IsValid()){
		// The attribute is the password of installations from before the parameter: it is kept there once
		if (m_passwordParamCompPtr->GetText().isEmpty() && !(*m_passwordAttrPtr).isEmpty()){
			m_passwordParamCompPtr->SetText(QString::fromUtf8(*m_passwordAttrPtr));
		}
	}
	else{
		BaseClass2::SetPassword(*m_passwordAttrPtr);
	}
}


// reimplemented (IDatabaseLoginSettings)

QString CDatabaseAccessSettingsComp::GetPassword() const
{
	// A password not moved yet (the parameter refused it) is still the one of the settings
	if (m_passwordParamCompPtr.IsValid() && m_password.isEmpty()){
		return m_passwordParamCompPtr->GetText();
	}

	return BaseClass2::GetPassword();
}


void CDatabaseAccessSettingsComp::SetPassword(const QString& password)
{
	if (!m_passwordParamCompPtr.IsValid()){
		BaseClass2::SetPassword(password);

		return;
	}

	if (m_passwordParamCompPtr->GetText() != password){
		istd::CChangeNotifier changeNotifier(this);

		m_passwordParamCompPtr->SetText(password);
	}
}


// reimplemented (iser::ISerializable)

bool CDatabaseAccessSettingsComp::Serialize(iser::IArchive& archive)
{
	// With the parameter m_password stays empty, so no password is written
	const bool retVal = BaseClass2::Serialize(archive);

	if (retVal && !archive.IsStoring()){
		MovePasswordToParam();
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CDatabaseAccessSettingsComp::CopyFrom(const IChangeable& object, CompatibilityMode mode)
{
	const bool retVal = BaseClass2::CopyFrom(object, mode);
	if (retVal){
		MovePasswordToParam();
	}

	return retVal;
}


bool CDatabaseAccessSettingsComp::IsEqual(const IChangeable& object) const
{
	if (!m_passwordParamCompPtr.IsValid()){
		return BaseClass2::IsEqual(object);
	}

	// Compared with the password of the parameter
	CDatabaseAccessSettings current;
	current.CopyFrom(*this);

	return current.IsEqual(object);
}


// protected methods

void CDatabaseAccessSettingsComp::MovePasswordToParam()
{
	if (!m_passwordParamCompPtr.IsValid() || m_password.isEmpty()){
		return;
	}

	if (m_passwordParamCompPtr->GetText() != m_password){
		m_passwordParamCompPtr->SetText(m_password);
	}

	// Only a password the parameter really keeps leaves the settings; otherwise it would be lost on the next save
	if (m_passwordParamCompPtr->GetText() == m_password){
		m_password.clear();
	}
}


} // namespace imtdb


