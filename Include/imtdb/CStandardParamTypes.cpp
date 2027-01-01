// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CStandardParamTypes.h>


// STL includes
#include <cmath>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QUrl>

// ACF includes
#include <istd/CChangeGroup.h>
#include <iser/CJsonMemWriteArchive.h>
#include <ilog/ITracingConfiguration.h>
#include <ifile/IRelativeFilePath.h>
#include <iprm/IEnableableParam.h>
#include <iprm/IIdParam.h>
#include <iprm/INameParam.h>
#include <iprm/IOptionsManager.h>
#include <iprm/IParamsManager.h>
#include <iprm/ISelectionParam.h>
#include <iprm/ITextParam.h>

// ACF-Solutions includes
#include <imeas/INumericConstraints.h>
#include <imeas/INumericValue.h>

// ImtCore includes
#include <imtapp/ISchedulerParams.h>
#include <imtbase/IUrlParam.h>
#include <imtcom/IServerConnectionInterface.h>
#include <imtdb/IDatabaseLoginSettings.h>
#include <imtdb/TStoredParamType.h>


namespace imtdb
{


namespace
{


class CTextType: public TStoredParamType<iprm::ITextParam>
{
public:
	CTextType(): TStoredParamType("Text", 1){}

protected:
	virtual void ReadParam(const iprm::ITextParam& param, QJsonObject& value) const override
	{
		value[QLatin1StringView("text")] = param.GetText();
	}

	virtual bool WriteParam(iprm::ITextParam& param, const QJsonObject& value, QString& /*errorMessage*/) const override
	{
		param.SetText(value.value(QLatin1StringView("text")).toString());

		return true;
	}
};


class CNameType: public TStoredParamType<iprm::INameParam>
{
public:
	CNameType(): TStoredParamType("Name", 1){}

protected:
	virtual void ReadParam(const iprm::INameParam& param, QJsonObject& value) const override
	{
		value[QLatin1StringView("name")] = param.GetName();
	}

	virtual bool WriteParam(iprm::INameParam& param, const QJsonObject& value, QString& /*errorMessage*/) const override
	{
		param.SetName(value.value(QLatin1StringView("name")).toString());

		return true;
	}
};


class CIdType: public TStoredParamType<iprm::IIdParam>
{
public:
	CIdType(): TStoredParamType("Id", 1){}

protected:
	virtual void ReadParam(const iprm::IIdParam& param, QJsonObject& value) const override
	{
		value[QLatin1StringView("id")] = QString::fromUtf8(param.GetId());
	}

	virtual bool WriteParam(iprm::IIdParam& param, const QJsonObject& value, QString& /*errorMessage*/) const override
	{
		param.SetId(value.value(QLatin1StringView("id")).toString().toUtf8());

		return true;
	}
};


class CEnableableType: public TStoredParamType<iprm::IEnableableParam>
{
public:
	CEnableableType(): TStoredParamType("Enableable", 1){}

protected:
	virtual void ReadParam(const iprm::IEnableableParam& param, QJsonObject& value) const override
	{
		value[QLatin1StringView("isEnabled")] = param.IsEnabled();
	}

	virtual bool WriteParam(iprm::IEnableableParam& param, const QJsonObject& value, QString& errorMessage) const override
	{
		if (!param.SetEnabled(value.value(QLatin1StringView("isEnabled")).toBool())){
			errorMessage = QStringLiteral("the parameter cannot be switched");

			return false;
		}

		return true;
	}
};


class CNumberType: public TStoredParamType<imeas::INumericValue>
{
public:
	CNumberType(): TStoredParamType("Number", 1){}

	// reimplemented (imtdb::IStoredParamType)
	virtual bool MigrateValue(QByteArray& typeId, int& version, QJsonObject& value) const override
	{
		// A number that was a text parameter before
		if ((typeId == "Text") && (version == 1)){
			bool isNumber = false;
			const double number = value.value(QLatin1StringView("text")).toString().trimmed().toDouble(&isNumber);
			if (!isNumber || !std::isfinite(number)){
				return false;
			}

			typeId = GetTypeId();
			version = 1;
			value = QJsonObject({{QStringLiteral("values"), QJsonArray({number})}});

			return true;
		}

		return false;
	}

protected:
	virtual void ReadParam(const imeas::INumericValue& param, QJsonObject& value) const override
	{
		QJsonArray numbers;
		const imath::CVarVector values = param.GetValues();
		for (int index = 0; index < values.GetElementsCount(); ++index){
			numbers.append(values[index]);
		}

		value[QLatin1StringView("values")] = numbers;
	}

	virtual bool WriteParam(imeas::INumericValue& param, const QJsonObject& value, QString& errorMessage) const override
	{
		const QJsonArray numbers = value.value(QLatin1StringView("values")).toArray();
		const imeas::INumericConstraints* constraintsPtr = param.GetNumericConstraints();

		imath::CVarVector values(int(numbers.size()));
		for (int index = 0; index < numbers.size(); ++index){
			double number = numbers.at(index).toDouble();

			// The limits can be changed since the value was stored
			const imath::IUnitInfo* unitInfoPtr = (constraintsPtr != nullptr) ? constraintsPtr->GetNumericValueUnitInfo(index) : nullptr;
			if ((unitInfoPtr != nullptr) && unitInfoPtr->GetValueRange().IsValid()){
				number = unitInfoPtr->GetValueRange().GetClipped(number);
			}

			values[index] = number;
		}

		if (!param.SetValues(values)){
			errorMessage = QStringLiteral("the parameter does not accept the values");

			return false;
		}

		return true;
	}
};


class CSelectionType: public TStoredParamType<iprm::ISelectionParam>
{
public:
	CSelectionType(): TStoredParamType("Selection", 1){}

	// reimplemented (imtdb::IStoredParamType)
	virtual bool IsParamSupported(const iser::ISerializable& param) const override
	{
		// A list of parameter sets is a selection too, but it is more than that. The same are a set with a selection and a list of options
		// that can be changed
		const iprm::IOptionsManager* optionsManagerPtr = dynamic_cast<const iprm::IOptionsManager*>(&param);
		const int changeFlags =
					iprm::IOptionsManager::OOF_SUPPORT_RENAME |
					iprm::IOptionsManager::OOF_SUPPORT_INSERT |
					iprm::IOptionsManager::OOF_SUPPORT_DELETE |
					iprm::IOptionsManager::OOF_SUPPORT_SWAP |
					iprm::IOptionsManager::OOF_SUPPORT_ENABLING;

		return		TStoredParamType::IsParamSupported(param) &&
					(dynamic_cast<const iprm::IParamsManager*>(&param) == nullptr) &&
					(dynamic_cast<const iprm::IParamsSet*>(&param) == nullptr) &&
					((optionsManagerPtr == nullptr) || ((optionsManagerPtr->GetOptionOperationFlags() & changeFlags) == 0));
	}

protected:
	virtual void ReadParam(const iprm::ISelectionParam& param, QJsonObject& value) const override
	{
		const int selectedIndex = param.GetSelectedOptionIndex();

		const iprm::IOptionsList* optionsPtr = param.GetSelectionConstraints();
		if ((optionsPtr != nullptr) && (selectedIndex >= 0) && (selectedIndex < optionsPtr->GetOptionsCount())){
			const QByteArray optionId = optionsPtr->GetOptionId(selectedIndex);
			if (!optionId.isEmpty()){
				value[QLatin1StringView("optionId")] = QString::fromUtf8(optionId);

				return;
			}
		}

		value[QLatin1StringView("optionIndex")] = qMax(selectedIndex, int(iprm::ISelectionParam::NO_SELECTION));
	}

	virtual bool WriteParam(iprm::ISelectionParam& param, const QJsonObject& value, QString& errorMessage) const override
	{
		const iprm::IOptionsList* optionsPtr = param.GetSelectionConstraints();

		int newIndex = value.value(QLatin1StringView("optionIndex")).toInt(iprm::ISelectionParam::NO_SELECTION);

		if (value.contains(QLatin1StringView("optionId"))){
			const QByteArray optionId = value.value(QLatin1StringView("optionId")).toString().toUtf8();

			newIndex = iprm::ISelectionParam::NO_SELECTION;
			for (int index = 0; (optionsPtr != nullptr) && (index < optionsPtr->GetOptionsCount()); ++index){
				if (optionsPtr->GetOptionId(index) == optionId){
					newIndex = index;
					break;
				}
			}

			if (newIndex < 0){
				errorMessage = QStringLiteral("the option '%1' does not exist").arg(QString::fromUtf8(optionId));

				return false;
			}
		}

		if (!param.SetSelectedOptionIndex(newIndex)){
			errorMessage = QStringLiteral("the option %1 cannot be selected").arg(newIndex);

			return false;
		}

		return true;
	}
};


class CFileNameType: public TStoredParamType<ifile::IFileNameParam>
{
public:
	CFileNameType(): TStoredParamType("FileName", 1){}

protected:
	virtual void ReadParam(const ifile::IFileNameParam& param, QJsonObject& value) const override
	{
		QString path = param.GetPath();

		const QString basePath = GetBasePath(param);
		if (!basePath.isEmpty() && !path.isEmpty()){
			path = QDir(basePath).relativeFilePath(path);
		}

		value[QLatin1StringView("path")] = path;
	}

	virtual bool WriteParam(ifile::IFileNameParam& param, const QJsonObject& value, QString& /*errorMessage*/) const override
	{
		QString path = value.value(QLatin1StringView("path")).toString();

		const QString basePath = GetBasePath(param);
		if (!basePath.isEmpty() && !path.isEmpty()){
			path = QDir::cleanPath(QDir(basePath).absoluteFilePath(path));
		}

		param.SetPath(path);

		return true;
	}

private:
	static QString GetBasePath(const ifile::IFileNameParam& param)
	{
		const ifile::IRelativeFilePath* relativePathPtr = dynamic_cast<const ifile::IRelativeFilePath*>(&param);

		return (relativePathPtr != nullptr) ? relativePathPtr->GetBasePath() : QString();
	}
};


class CUrlType: public TStoredParamType<imtbase::IUrlParam>
{
public:
	CUrlType(): TStoredParamType("Url", 1){}

	// reimplemented (imtdb::IStoredParamType)
	virtual QString GetLostContent(const iser::ISerializable& param) const override
	{
		const imtbase::IUrlParam* urlParamPtr = dynamic_cast<const imtbase::IUrlParam*>(&param);
		if ((urlParamPtr != nullptr) && !urlParamPtr->GetUrl().password().isEmpty()){
			return QStringLiteral("the password of the URL is not stored, a password belongs to the secret store");
		}

		return QString();
	}

protected:
	virtual void ReadParam(const imtbase::IUrlParam& param, QJsonObject& value) const override
	{
		value[QLatin1StringView("url")] = param.GetUrl().toString(QUrl::FullyEncoded | QUrl::RemovePassword);
	}

	virtual bool WriteParam(imtbase::IUrlParam& param, const QJsonObject& value, QString& errorMessage) const override
	{
		const QUrl url(value.value(QLatin1StringView("url")).toString(), QUrl::StrictMode);
		if (!url.isEmpty() && !url.isValid()){
			errorMessage = QStringLiteral("the URL is not valid");

			return false;
		}

		if (!param.SetUrl(url)){
			errorMessage = QStringLiteral("the parameter does not accept the URL");

			return false;
		}

		return true;
	}
};


class CTracingLevelType: public TStoredParamType<ilog::ITracingConfiguration>
{
public:
	CTracingLevelType(): TStoredParamType("TracingLevel", 1){}

protected:
	virtual void ReadParam(const ilog::ITracingConfiguration& param, QJsonObject& value) const override
	{
		value[QLatin1StringView("level")] = param.GetTracingLevel();
	}

	virtual bool WriteParam(ilog::ITracingConfiguration& param, const QJsonObject& value, QString& /*errorMessage*/) const override
	{
		param.SetTracingLevel(value.value(QLatin1StringView("level")).toInt());

		return true;
	}
};


class CScheduleType: public TStoredParamType<imtapp::ISchedulerParams>
{
public:
	CScheduleType(): TStoredParamType("Schedule", 1){}

protected:
	virtual void ReadParam(const imtapp::ISchedulerParams& param, QJsonObject& value) const override
	{
		const QDateTime& startTime = param.GetStartTime();

		// The schedule is a wall clock time ("at 4:00"), so it has no time zone
		value[QLatin1StringView("startTime")] = startTime.isValid() ? startTime.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")) : QString();
		value[QLatin1StringView("interval")] = param.GetInterval();
	}

	virtual bool WriteParam(imtapp::ISchedulerParams& param, const QJsonObject& value, QString& errorMessage) const override
	{
		const QString startTimeText = value.value(QLatin1StringView("startTime")).toString();
		const QDateTime startTime = QDateTime::fromString(startTimeText, QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
		if (!startTimeText.isEmpty() && !startTime.isValid()){
			errorMessage = QStringLiteral("the start time does not exist");

			return false;
		}

		istd::CChangeGroup changeGroup(&param);

		param.SetStartTime(startTime);
		param.SetInterval(value.value(QLatin1StringView("interval")).toInt());

		return true;
	}
};


class CDatabaseAccessType: public TStoredParamType<imtdb::IDatabaseLoginSettings>
{
public:
	CDatabaseAccessType(): TStoredParamType("DatabaseAccess", 1){}

	// reimplemented (imtdb::IStoredParamType)
	virtual QString GetLostContent(const iser::ISerializable& param) const override
	{
		// Only the settings themselves know whether the password is in a secret store: they do not serialize it then
		iser::CJsonMemWriteArchive archive(nullptr, false);
		if (const_cast<iser::ISerializable&>(param).Serialize(archive)){
			const QJsonObject content = QJsonDocument::fromJson(archive.GetData()).object();
			if (!content.value(QLatin1StringView("Password")).toString().isEmpty()){
				return QStringLiteral("the password is not in a secret store (PasswordParam of the database access settings) and is not stored");
			}
		}

		return QString();
	}

protected:
	virtual void ReadParam(const imtdb::IDatabaseLoginSettings& param, QJsonObject& value) const override
	{
		// The password is left out on purpose: GetPassword() would give the secret of the secret store
		value[QLatin1StringView("host")] = param.GetHost();
		value[QLatin1StringView("port")] = param.GetPort();
		value[QLatin1StringView("databaseName")] = param.GetDatabaseName();
		value[QLatin1StringView("databasePath")] = param.GetDatabasePath();
		value[QLatin1StringView("userName")] = param.GetUserName();
		value[QLatin1StringView("isSslRequired")] = IsSslRequired(param);
	}

	virtual bool WriteParam(imtdb::IDatabaseLoginSettings& param, const QJsonObject& value, QString& /*errorMessage*/) const override
	{
		istd::CChangeGroup changeGroup(&param);

		param.SetHost(value.value(QLatin1StringView("host")).toString());
		param.SetPort(value.value(QLatin1StringView("port")).toInt());
		param.SetDatabaseName(value.value(QLatin1StringView("databaseName")).toString());
		param.SetDatabasePath(value.value(QLatin1StringView("databasePath")).toString());
		param.SetUserName(value.value(QLatin1StringView("userName")).toString());

		const bool isSslRequired = value.value(QLatin1StringView("isSslRequired")).toBool();
		if (isSslRequired != IsSslRequired(param)){
			const int otherFlags = param.GetConnectionFlags() & ~(IDatabaseLoginSettings::COF_SSL | IDatabaseLoginSettings::COF_NO_SECURITY);
			param.SetConnectionFlags(otherFlags | (isSslRequired ? IDatabaseLoginSettings::COF_SSL : IDatabaseLoginSettings::COF_NO_SECURITY));
		}

		return true;
	}

private:
	static bool IsSslRequired(const imtdb::IDatabaseLoginSettings& param)
	{
		return (param.GetConnectionFlags() & IDatabaseLoginSettings::COF_SSL) != 0;
	}
};


class CServerConnectionType: public TStoredParamType<imtcom::IServerConnectionInterface>
{
public:
	CServerConnectionType(): TStoredParamType("ServerConnection", 1){}

protected:
	virtual void ReadParam(const imtcom::IServerConnectionInterface& param, QJsonObject& value) const override
	{
		const int flags = param.GetConnectionFlags();

		QJsonArray protocols;
		const imtcom::IServerConnectionInterface::ProtocolTypes supportedProtocols = param.GetSupportedProtocols();
		for (const imtcom::IServerConnectionInterface::ProtocolType protocol : supportedProtocols){
			const QString protocolName = GetProtocolName(protocol);
			if (protocolName.isEmpty()){
				continue;
			}

			protocols.append(QJsonObject({
						{QStringLiteral("protocol"), protocolName},
						{QStringLiteral("port"), param.GetPort(protocol)},
						{QStringLiteral("path"), param.GetPath(protocol)}}));
		}

		value[QLatin1StringView("host")] = param.GetHost();
		value[QLatin1StringView("isSecure")] = (flags & imtcom::IServerConnectionInterface::CF_SECURE) != 0;
		value[QLatin1StringView("isWebSocketSameOrigin")] = (flags & imtcom::IServerConnectionInterface::CF_WEBSOCKET_SAME_ORIGIN) != 0;
		value[QLatin1StringView("protocols")] = protocols;
	}

	virtual bool WriteParam(imtcom::IServerConnectionInterface& param, const QJsonObject& value, QString& /*errorMessage*/) const override
	{
		istd::CChangeGroup changeGroup(&param);

		param.SetHost(value.value(QLatin1StringView("host")).toString());

		int flags = imtcom::IServerConnectionInterface::WithSecureMode(
					param.GetConnectionFlags(),
					value.value(QLatin1StringView("isSecure")).toBool());
		flags &= ~imtcom::IServerConnectionInterface::CF_WEBSOCKET_SAME_ORIGIN;
		if (value.value(QLatin1StringView("isWebSocketSameOrigin")).toBool()){
			flags |= imtcom::IServerConnectionInterface::CF_WEBSOCKET_SAME_ORIGIN;
		}
		param.SetConnectionFlags(flags);

		// A protocol that is not in the value keeps its port, a protocol that the parameter does not know any more is left out
		const imtcom::IServerConnectionInterface::ProtocolTypes supportedProtocols = param.GetSupportedProtocols();
		const QJsonArray protocols = value.value(QLatin1StringView("protocols")).toArray();
		for (const QJsonValue& protocolValue : protocols){
			const QJsonObject protocolObject = protocolValue.toObject();
			for (const imtcom::IServerConnectionInterface::ProtocolType protocol : supportedProtocols){
				if (GetProtocolName(protocol) == protocolObject.value(QLatin1StringView("protocol")).toString()){
					param.SetPort(protocol, protocolObject.value(QLatin1StringView("port")).toInt());
					param.SetPath(protocol, protocolObject.value(QLatin1StringView("path")).toString());
				}
			}
		}

		return true;
	}

private:
	/// The names of the schema; they do not follow the enumeration of the interface, so it can be changed
	static QString GetProtocolName(imtcom::IServerConnectionInterface::ProtocolType protocol)
	{
		switch (protocol){
		case imtcom::IServerConnectionInterface::PT_HTTP:
			return QStringLiteral("Http");

		case imtcom::IServerConnectionInterface::PT_WEBSOCKET:
			return QStringLiteral("WebSocket");

		case imtcom::IServerConnectionInterface::PT_FILE:
			return QStringLiteral("File");

		case imtcom::IServerConnectionInterface::PT_GRPC:
			return QStringLiteral("Grpc");

		default:
			return QString();
		}
	}
};


} // anonymous namespace


// public methods

CStandardParamTypes::CStandardParamTypes()
{
	AddType(std::make_shared<CDatabaseAccessType>());
	AddType(std::make_shared<CServerConnectionType>());
	AddType(std::make_shared<CScheduleType>());
	AddType(std::make_shared<CTracingLevelType>());
	AddType(std::make_shared<CUrlType>());
	AddType(std::make_shared<CFileNameType>());
	AddType(std::make_shared<CNumberType>());
	AddType(std::make_shared<CSelectionType>());
	AddType(std::make_shared<CEnableableType>());
	AddType(std::make_shared<CTextType>());
	AddType(std::make_shared<CNameType>());
	AddType(std::make_shared<CIdType>());
}


} // namespace imtdb


