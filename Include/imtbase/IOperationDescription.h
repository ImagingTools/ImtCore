// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/ISerializable.h>


namespace imtbase
{


/**
	Description of one change made to a document: one entry of the changelog of an operation.

	A change generator (\ref IDocumentChangeGenerator) creates the entries when it compares two versions
	of a document; \ref IOperationContext carries them with the operation, and the database stores them
	with the revision. The entry describes the change in data, not in text for the user: the generator
	that created it turns it into readable text (\ref IDocumentChangeGenerator::GetOperationDescription),
	translated into the language of the reader.

	Entries are persistent: the changelog of a revision written today is read by later versions of the
	software. The meaning of a key or of a value, once written, must therefore stay the same.
*/
class IOperationDescription: virtual public iser::ISerializable
{
public:
	/**
		Type of the change, for example \c Change, \c Set or \c Clear for an attribute, \c Create or
		\c Remove for the document, or a type defined by a generator (\c AddRole, \c AddElement, ...).
		The standard types are those that \ref CDocumentChangeGeneratorCompBase describes itself; any
		other type is described by the generator that defined it.
	*/
	virtual QByteArray GetOperationTypeId() const = 0;

	/**
		Stable technical identifier of the changed attribute, for example \c Name or a path such as
		\c Product/Regions/region/Threshold. It is not translated and identifies the attribute across
		revisions. Empty when the change concerns the whole document (\c Create, \c Remove, ...).
	*/
	virtual QByteArray GetKey() const = 0;

	/**
		Name of the changed attribute for the user, in the source language. It is translated when the
		change is described (context \c Attribute), so it is the untranslated text, not the text of the
		language in which the change was made.
	*/
	virtual QString GetKeyName() const = 0;

	/**
		Value of the attribute before the change.

		The value is not a serialized object. It is a text in UTF-8, in the form that the generator chose
		for the attribute:
		- text attributes: the text itself;
		- numbers: the number in the C locale (\c 12.5, never \c 12,5);
		- flags: the untranslated words \c Yes and \c No;
		- dates: ISO 8601 (\c yyyy-MM-dd);
		- references to other objects and list items: the ID of the object or of the item, which the
		  generator resolves to a name when it describes the change (for list changes such as
		  \c AddRole or \c RemoveRole only one of both values is set).

		An empty value means that the attribute had no value: the change set it (\c Set) or the item was
		added. Only the generator that created the entry knows the form of its values, so other code must
		not interpret them; it shows them as text at most.
	*/
	virtual QByteArray GetOldValue() const = 0;

	/**
		Value of the attribute after the change, in the same form as \ref GetOldValue. An empty value
		means that the attribute has no value any more: the change cleared it (\c Clear) or the item was
		removed.
	*/
	virtual QByteArray GetNewValue() const = 0;
};


} // namespace imtbase


