// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/ITracingConfiguration.h>
#include <iprm/CTextParam.h>
#include <istd/CChangeNotifier.h>

// ACF-Solutions includes
#include <imeas/CGeneralNumericConstraints.h>
#include <imeas/CSimpleNumericValue.h>

// ImtCore includes
#include <imtcrypt/ISecretParam.h>
#include <imtcrypt/ISecretTextParam.h>


/**
	Parameters of the tests of stored parameters, that exist only as components or have no public class.
*/
class CTestTracingParam: virtual public ilog::ITracingConfiguration, virtual public iser::ISerializable
{
public:
	// reimplemented (ilog::ITracingConfiguration)
	virtual int GetTracingLevel() const override;
	virtual void SetTracingLevel(int tracingLevel) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

private:
	int m_tracingLevel = -1;
};


/**
	Number with limits.
*/
class CTestNumberParam: public imeas::CSimpleNumericValue
{
public:
	explicit CTestNumberParam(const istd::CRange& range);

	// reimplemented (imeas::INumericValue)
	virtual const imeas::INumericConstraints* GetNumericConstraints() const override;

private:
	imeas::CGeneralNumericConstraints m_constraints;
};


/**
	Secret that is in a secret store (it serializes an empty text, as CSecretParamComp does) or not.
*/
class CTestSecretParam: public iprm::CTextParam, virtual public imtcrypt::ISecretParam
{
public:
	explicit CTestSecretParam(bool hasStore);

	// reimplemented (imtcrypt::ISecretParam)
	virtual QByteArray GetSecretName() const override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

private:
	bool m_hasStore;
};


/**
	Secret that is encrypted in the settings file, as CProtectedTextParamComp does.
*/
class CTestProtectedParam: public iprm::CTextParam, virtual public imtcrypt::ISecretTextParam
{
};


/**
	Text that is never written to a settings file, as CTextParamComp with SerializeParams off.
*/
class CTestTemporaryParam: public iprm::CTextParam
{
public:
	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;
};


