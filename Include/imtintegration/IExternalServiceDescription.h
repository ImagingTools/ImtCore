// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtintegration
{


/**
	How the work reaches an external service.
*/
namespace WorkMode
{


/// The user exchanges files with the service on his own.
inline const QByteArray s_manual = QByteArrayLiteral("manual");

/// A program on the computer of the user talks to the service.
inline const QByteArray s_local = QByteArrayLiteral("local");

/// The server calls the API of the service.
inline const QByteArray s_direct = QByteArrayLiteral("direct");


} // namespace WorkMode


/**
	Description of one external service, given by the product.

	\ingroup imtintegration
*/
class IExternalServiceDescription: virtual public istd::IPolymorphic
{
public:
	struct Description
	{
		/// Stable ID, stored with the settings and with the results of the service.
		QByteArray id;
		QString name;
		QString description;

		/// What the service is used for, \see IExternalServiceCatalog::Category.
		QByteArray categoryId;
		QString website;

		/// Supported values of WorkMode, the first one is the default.
		QByteArrayList workModes;

		/// A service nobody has configured yet is offered to the users.
		bool isEnabledByDefault = false;

		/// Protocol of a service with a language model, \see imtassist::CAssistantProviderPresets. Empty for other services.
		QByteArray presetId;

		/// Address of the API. Empty for the one of the preset.
		QString endpoint;

		/// The organization gives the address, e.g. of its own server.
		bool isEndpointEditable = false;

		/// Address read by the connection check. Empty for the list of models of the preset.
		QString checkEndpoint;

		/// Header and prefix of the API key for a service without preset.
		QByteArray authHeaderName;
		QByteArray authValuePrefix;

		/// Where the user gets the key.
		QString credentialHint;
	};

	typedef QList<Description> Descriptions;

	virtual Description GetDescription() const = 0;
};


} // namespace imtintegration


