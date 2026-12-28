// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QJsonObject>
#include <QtCore/QString>

// ACF includes
#include <iser/ISerializable.h>

// ImtCore includes
#include <imtbase/CJsonSchema.h>


namespace imtdb
{


/**
	Type of parameters as it is stored in a parameter file (CSqliteParamsSetPersistenceComp): how a parameter is written as a JSON value,
	and what this value looked like in earlier versions.

	The value is defined by a JSON schema for each version of the type. A value is checked against the schema of its version when it is
	read and when it is written, so a change of a parameter class that is not a new version is found at once and cannot get to the file.

	To change the value of a type:
	1. add the schema of the new version; the schemas of the old versions stay,
	2. increase the version,
	3. add the step from the previous version to MigrateValue().
*/
class IStoredParamType: virtual public istd::IPolymorphic
{
public:
	/**
		ID of the type in the file. It never changes.
	*/
	virtual QByteArray GetTypeId() const = 0;

	/**
		Version of the values that GetValue() gives and SetValue() takes.
	*/
	virtual int GetVersion() const = 0;

	/**
		Schema of the values of a version.
		\return	The schema or \c nullptr if there is no such version.
	*/
	virtual const imtbase::CJsonSchema* GetSchema(int version) const = 0;

	virtual bool IsParamSupported(const iser::ISerializable& param) const = 0;

	virtual bool GetValue(const iser::ISerializable& param, QJsonObject& value) const = 0;

	/**
		Set the value of a parameter.
		\param value			Value of the version GetVersion(), it is already checked against its schema.
		\param errorMessage	Reason of a refusal, without the value.
		\return \c false if the parameter cannot take the value; it is not changed then.
	*/
	virtual bool SetValue(iser::ISerializable& param, const QJsonObject& value, QString& errorMessage) const = 0;

	/**
		Convert a stored value by one step in the direction of the current version of this type.
		It can also be a value of another type, if a parameter was replaced by one of this type.
		\param typeId	Type of the value, it is changed with the value.
		\param version	Version of the value, it is changed with the value.
		\return \c false if there is no such step; the value is not changed then.
	*/
	virtual bool MigrateValue(QByteArray& typeId, int& version, QJsonObject& value) const = 0;

	/**
		Tell what of a parameter would be lost because this type does not store it, e.g. a password that is not in a secret store.
		\return	Text for the log, without the value; empty if nothing is lost.
	*/
	virtual QString GetLostContent(const iser::ISerializable& param) const = 0;
};


} // namespace imtdb


