// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTestParams.h"


// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>


// public methods of the class CTestTracingParam

// reimplemented (ilog::ITracingConfiguration)

int CTestTracingParam::GetTracingLevel() const
{
	return m_tracingLevel;
}


void CTestTracingParam::SetTracingLevel(int tracingLevel)
{
	istd::CChangeNotifier notifier(this);

	m_tracingLevel = tracingLevel;
}


// reimplemented (iser::ISerializable)

bool CTestTracingParam::Serialize(iser::IArchive& archive)
{
	static iser::CArchiveTag tag("TracingLevel", "Tracing level", iser::CArchiveTag::TT_LEAF);

	return archive.BeginTag(tag) && archive.Process(m_tracingLevel) && archive.EndTag(tag);
}


// public methods of the class CTestNumberParam

CTestNumberParam::CTestNumberParam(const istd::CRange& range)
{
	m_constraints.InsertValueInfo("Value", "", "Value", imath::CGeneralUnitInfo(imath::IUnitInfo::UT_UNKNOWN, "", 1, range));

	m_values.SetElementsCount(1, range.GetMinValue());
}


// reimplemented (imeas::INumericValue)

const imeas::INumericConstraints* CTestNumberParam::GetNumericConstraints() const
{
	return &m_constraints;
}


// public methods of the class CTestSecretParam

CTestSecretParam::CTestSecretParam(bool hasStore)
	:m_hasStore(hasStore)
{
}


// reimplemented (imtcrypt::ISecretParam)

QByteArray CTestSecretParam::GetSecretName() const
{
	return "test/secret";
}


// reimplemented (iser::ISerializable)

bool CTestSecretParam::Serialize(iser::IArchive& archive)
{
	if (!m_hasStore){
		return iprm::CTextParam::Serialize(archive);
	}

	static iser::CArchiveTag tag("Text", "Text", iser::CArchiveTag::TT_LEAF);
	QString value;

	return archive.BeginTag(tag) && archive.Process(value) && archive.EndTag(tag);
}


// public methods of the class CTestTemporaryParam

// reimplemented (iser::ISerializable)

bool CTestTemporaryParam::Serialize(iser::IArchive& /*archive*/)
{
	return true;
}


