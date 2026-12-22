// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/imtbase.h>


// Qt includes
#include <QtCore/QSet>


// ACF includes
#include <iqt/iqt.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>


namespace imtbase
{


QString TranslateAttributeText(const iqt::ITranslationManager* translationManagerPtr, const QString& text, const QByteArray& languageId)
{
	if (translationManagerPtr == nullptr || text.isEmpty()){
		return text;
	}

	return QString::fromUtf8(iqt::GetTranslation(translationManagerPtr, text.toUtf8(), languageId, QByteArrayLiteral("Attribute")));
}


QString GetWriteFailureMessage(const IObjectCollection& collection, const QString& failureMessage)
{
	if (collection.GetLastOperationStatus() == IObjectCollection::OS_CONFLICT){
		return QStringLiteral("The document was changed by another user at the same time. Reload it and save your changes again.");
	}

	return failureMessage;
}


QByteArrayList UniqueIds(const QByteArrayList& ids)
{
	QByteArrayList retVal;
	QSet<QByteArray> seen;
	for (const QByteArray& id : ids){
		if (!id.isEmpty() && !seen.contains(id)){
			seen.insert(id);
			retVal.append(id);
		}
	}

	return retVal;
}


} // namespace imtbase


