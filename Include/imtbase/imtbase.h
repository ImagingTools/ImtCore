// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// C++ includes
#include <limits>

// Qt includes
#include <QtCore/QList>
#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QUuid>

// ACF includes
#include <iprm/IParamsSet.h>


namespace iqt
{
	class ITranslationManager;
}


/**
	Basic functionality and interfaces
	This package is system independent.
*/
namespace imtbase
{


class IObjectCollection;

/**
	\brief This is a similar implementation from the Guidelines Support Library (GSL), which is used deliberately for explicit type narrowing. 
	 \details 
		Meaning "I know thatthere is a narrowing here, and I take responsibility for myself" 
		Makes a clear narrowing
		DOES NOT check for overflow (in release mode)
		Just a static_cast, but semantically expressive 
		\note Use it carefully. Only for old code or 3rd party functions which can't be changed 
		\code{.cpp} 
			QList<int> list; 
			int numberOfElements = list.size(); ///< generates warning 
			int iNumberOfElements = narrow_cast<int>(list.size()); ///< no warning => explicit narrowing 
		\endcode
*/
template <class T, class U>
constexpr T narrow_cast(U v) noexcept
{
	// Q_ASSERT(v <= std::numeric_limits<T>::max());

	return static_cast<T>(v);
}

/**
	\todo Move to imtrest
*/
static const inline QByteArray s_protocolVersionHeaderId = QByteArrayLiteral("X-Protocol-Version");
static const inline QByteArray s_authenticationTokenHeaderId = QByteArrayLiteral("x-authentication-token");
static const inline QByteArray s_productIdHeaderId = QByteArrayLiteral("productid");
// The token of the product server a request comes through; the user of the request has a token of its own
static const inline QByteArray s_serverTokenHeaderId = QByteArrayLiteral("x-server-token");
static const inline QByteArray s_permissionPathHeaderId = QByteArrayLiteral("permissionPath");
static const inline QByteArray s_languageIdHeaderId = QByteArrayLiteral("languageid");
// Unique ID of a client request; e.g. a DocumentChanged notification names the request that made the change
static const inline QByteArray s_requestIdHeaderId = QByteArrayLiteral("X-Request-ID");
// ID of the document action a server-side request writes into (see imtdb::IDocumentActionJournal); set only by the server itself,
// the context creators remove it from the requests of clients
static const inline QByteArray s_documentActionHeaderId = QByteArrayLiteral("x-imt-document-action");


/**
	A text of an .acc file in the given language: the texts of the attributes are translated in the context "Attribute".
*/
QString TranslateAttributeText(const iqt::ITranslationManager* translationManagerPtr, const QString& text, const QByteArray& languageId);

/**
	The message of a failed write to \a collection for its caller: a concurrent change of the same object
	(IObjectCollection::OS_CONFLICT) has its own message, every other failure gets \a failureMessage.
*/
QString GetWriteFailureMessage(const IObjectCollection& collection, const QString& failureMessage);


inline bool isValidUuid(const QByteArray& value)
{
	if (value.isEmpty()){
		return false;
	}

	QString idText = QString::fromUtf8(value).trimmed();
	if (idText.compare(QStringLiteral("null"), Qt::CaseInsensitive) == 0){
		return false;
	}

	if (!idText.startsWith('{')){
		idText.prepend('{');
	}
	if (!idText.endsWith('}')){
		idText.append('}');
	}

	const QUuid uuid(idText);
	return !uuid.isNull();
}


/**
	Tells whether \a paramsSet holds the parameter \a paramId of another type than \a Interface. A selection that cannot apply
	such a parameter is not made, instead of being made without it.
*/
template<class Interface>
bool HasParameterOfAnotherType(const iprm::IParamsSet& paramsSet, const QByteArray& paramId)
{
	const iser::ISerializable* parameterPtr = paramsSet.GetParameter(paramId);

	return parameterPtr != nullptr && dynamic_cast<const Interface*>(parameterPtr) == nullptr;
}



/**
	The IDs once each, in their order and without empty ones: a list can have tens of thousands of them.
*/
QByteArrayList UniqueIds(const QByteArrayList& ids);


} // namespace imtbase


