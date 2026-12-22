#include <controlsgallerygql/CContactInfoCollectionControllerComp.h>


// ImtCore includes
#include <imtaccount/CContactInfo.h>
#include <imtservergql/CTagInfoRepresentation.h>

// ControlsGallery includes
#include <GeneratedFiles/controlsgallerysdl/SDL/1.0/CPP/ContactInfos.h>



namespace controlsgallerygql
{


// protected methods

// reimplemented (sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase)

sdl::V1_0::imtbase::CVisualStatus CContactInfoCollectionControllerComp::OnGetObjectVisualStatus(
			const sdl::V1_0::imtbase::CGetObjectVisualStatusGqlRequest& getObjectVisualStatusRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtbase::CVisualStatus response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CDeviceCollectionControllerComp");
		return sdl::V1_0::imtbase::CVisualStatus();
	}

	sdl::V1_0::imtbase::GetObjectVisualStatusRequestArguments arguments = getObjectVisualStatusRequest.GetRequestedArguments();

	QByteArray objectId;
	if (arguments.input->objectId.has_value()){
		objectId = *arguments.input->objectId;
	}

	response.objectId = objectId;

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		const imtaccount::CContactInfo* contactInfoPtr = dynamic_cast<const imtaccount::CContactInfo*>(dataPtr.GetPtr());
		if (contactInfoPtr != nullptr){
			QString firstName = contactInfoPtr->GetNameField(imtaccount::CContactInfo::NFT_FIRST_NAME);
			QString lastName = contactInfoPtr->GetNameField(imtaccount::CContactInfo::NFT_LAST_NAME);
			
			response.text = firstName + QStringLiteral(" ") + lastName;
		}
	}

	return response;
}


// reimplemented (sdl::V1_0::controlsgallery::CContactInfoCollectionControllerCompBase)

bool CContactInfoCollectionControllerComp::CreateRepresentationFromObject(
			const ::imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::controlsgallery::CContactInfoListGqlRequest& contactInfoListRequest,
			sdl::V1_0::controlsgallery::CContactInfoItemData& representationObject,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CDeviceCollectionControllerComp");
		return false;
	}
	
	QByteArray objectId = objectCollectionIterator.GetObjectId();

	const imtaccount::CContactInfo* contactInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (objectCollectionIterator.GetObjectData(dataPtr)){
		contactInfoPtr = dynamic_cast<const imtaccount::CContactInfo*>(dataPtr.GetPtr());
	}

	if (contactInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object '%1'").arg(objectId);
		SendErrorMessage(0, errorMessage, QStringLiteral("CContactInfoCollectionControllerComp"));

		return false;
	}

	sdl::V1_0::controlsgallery::ContactInfoListRequestInfo requestInfo = contactInfoListRequest.GetRequestInfo();

	if (requestInfo.items.isIdRequested){
		representationObject.id = objectId;
	}

	if (requestInfo.items.isTypeIdRequested){
		QByteArray collectionObjectId = objectCollectionIterator.GetObjectTypeId();
		representationObject.typeId = collectionObjectId;
	}

	if (requestInfo.items.isAddedRequested){
		QDateTime addedTime = objectCollectionIterator.GetElementInfo("Added").toDateTime().toUTC();

		QString added = addedTime.toLocalTime().toString("dd.MM.yyyy hh:mm:ss");
		representationObject.added = (added);
	}

	if (requestInfo.items.isFirstNameRequested){
		representationObject.firstName = contactInfoPtr->GetNameField(imtaccount::CContactInfo::NFT_FIRST_NAME);
	}

	if (requestInfo.items.isLastNameRequested){
		representationObject.lastName = contactInfoPtr->GetNameField(imtaccount::CContactInfo::NFT_LAST_NAME);
	}

	if (requestInfo.items.isEmailRequested){
		representationObject.email = contactInfoPtr->GetEmail();
	}

	if (requestInfo.items.isTimeStampRequested){
		QDateTime lastModifiedTime = objectCollectionIterator.GetElementInfo("Timestamp").toDateTime().toUTC();

		QString lastModified = lastModifiedTime.toLocalTime().toString("dd.MM.yyyy hh:mm:ss");
		representationObject.timeStamp = (lastModified);
	}

	if (requestInfo.items.isTagsRequested){
		imtservergql::CTagInfoRepresentation::FillTags(objectCollectionIterator, representationObject.tags);
	}

	return true;
}


bool CContactInfoCollectionControllerComp::CreateRepresentationFromObject(
			const istd::IChangeable& data,
			const sdl::V1_0::controlsgallery::CGetContactInfoGqlRequest& getContactInfoRequest,
			sdl::V1_0::controlsgallery::CContactInfoData& representationPayload,
			QString& errorMessage) const
{
	const imtaccount::CContactInfo* contactInfoPtr = dynamic_cast<const imtaccount::CContactInfo*>(&data);
	if (contactInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, QStringLiteral("CContactInfoCollectionControllerComp"));
		return false;
	}

	sdl::V1_0::controlsgallery::GetContactInfoRequestArguments arguments = getContactInfoRequest.GetRequestedArguments();

	QByteArray id;
	if (arguments.input->id){
		id = *arguments.input->id;
	}

	representationPayload.id = id;
	representationPayload.email = contactInfoPtr->GetEmail();
	representationPayload.firstName = contactInfoPtr->GetNameField(imtaccount::CContactInfo::NFT_FIRST_NAME);
	representationPayload.lastName = contactInfoPtr->GetNameField(imtaccount::CContactInfo::NFT_LAST_NAME);

	imtaccount::CContactInfo::GenderType genderType = contactInfoPtr->GetGenderType();
	switch (genderType){
	case imtaccount::IContactInfo::GT_DIVERSE:
		representationPayload.genderType = sdl::V1_0::controlsgallery::GenderType::DIVERSE;
		break;
	case imtaccount::IContactInfo::GT_FEMALE:
		representationPayload.genderType = sdl::V1_0::controlsgallery::GenderType::FEMALE;
	case imtaccount::IContactInfo::GT_MALE:
		break;
		representationPayload.genderType = sdl::V1_0::controlsgallery::GenderType::MALE;
		break;
	}

	QDate birthday = contactInfoPtr->GetBirthday();
	representationPayload.birthday = birthday.toString(Qt::DateFormat::ISODate);

	return true;
}


istd::IChangeableUniquePtr CContactInfoCollectionControllerComp::CreateObjectFromRepresentation(
			const sdl::V1_0::controlsgallery::CContactInfoData& contactInfoDataRepresentation,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CDeviceCollectionControllerComp");
		return nullptr;
	}

	int typeIdIndex = GetObjectTypeIdIndex("ContactInfo");
	if (typeIdIndex < 0){
		Q_ASSERT_X(false, "Type-ID: 'ContactInfo' unregistered", "CDeviceCollectionControllerComp");
		return nullptr;
	}
	
	istd::TUniqueInterfacePtr<istd::IChangeable> contactInstanceInfoPtr = m_objectFactCompPtr.CreateInstance(typeIdIndex);
	if (!contactInstanceInfoPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create contact info instance. Error: Invalid object");
		return nullptr;
	}

	imtaccount::CContactInfo* contactInfoPtr = dynamic_cast<imtaccount::CContactInfo*>(contactInstanceInfoPtr.GetPtr());
	if (contactInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast object to contact info. Error: Invalid object");
		return nullptr;
	}

	QByteArray objectId;
	if (!FillObjectFromRepresentation(contactInfoDataRepresentation, *contactInfoPtr, newObjectId, errorMessage)){
		return nullptr;
	}

	if (newObjectId.isEmpty()){
		newObjectId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}

	return contactInstanceInfoPtr.PopInterfacePtr();
}


bool CContactInfoCollectionControllerComp::UpdateObjectFromRepresentationRequest(
			const ::imtgql::CGqlRequest& rawGqlRequest,
			const sdl::V1_0::controlsgallery::CUpdateContactInfoGqlRequest& updateContactInfoRequest,
			istd::IChangeable& object,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CDeviceCollectionControllerComp");
		return false;
	}

	sdl::V1_0::controlsgallery::UpdateContactInfoRequestArguments inputArguments = updateContactInfoRequest.GetRequestedArguments();
	if (!inputArguments.input->item){
		I_CRITICAL();
		return false;
	}

	imtaccount::CContactInfo* contactInfoPtr = dynamic_cast<imtaccount::CContactInfo*>(&object);
	Q_ASSERT(contactInfoPtr != nullptr);

	sdl::V1_0::controlsgallery::CContactInfoData contactInfoData = *inputArguments.input->item;

	QByteArray objectId;
	if (!FillObjectFromRepresentation(contactInfoData, *contactInfoPtr, objectId, errorMessage)){
		return false;
	}

	return true;
}


// private methods

bool CContactInfoCollectionControllerComp::FillObjectFromRepresentation(
			const sdl::V1_0::controlsgallery::CContactInfoData& representation,
			istd::IChangeable& object,
			QByteArray& objectId,
			QString& /*errorMessage*/) const
{
	imtaccount::CContactInfo* contactInfoPtr = dynamic_cast<imtaccount::CContactInfo*>(&object);
	Q_ASSERT(contactInfoPtr != nullptr);

	if (representation.id){
		objectId = *representation.id;
	}

	if (representation.email){
		contactInfoPtr->SetEmail(*representation.email);
	}

	if (representation.firstName){
		contactInfoPtr->SetNameField(imtaccount::CContactInfo::NFT_FIRST_NAME, *representation.firstName);
	}

	if (representation.lastName){
		contactInfoPtr->SetNameField(imtaccount::CContactInfo::NFT_LAST_NAME, *representation.lastName);
	}

	if (representation.birthday){
		QString birthdayStr = *representation.birthday;
		QDate birthday = QDate::fromString(birthdayStr, Qt::DateFormat::ISODate);
		contactInfoPtr->SetBirthday(birthday);
	}

	if (representation.genderType){
		sdl::V1_0::controlsgallery::GenderType genderType = *representation.genderType;
		switch (genderType){
		case sdl::V1_0::controlsgallery::GenderType::DIVERSE:
			contactInfoPtr->SetGenderType(imtaccount::CContactInfo::GT_DIVERSE);
			break;
		case sdl::V1_0::controlsgallery::GenderType::MALE:
			contactInfoPtr->SetGenderType(imtaccount::CContactInfo::GT_MALE);
			break;
		case sdl::V1_0::controlsgallery::GenderType::FEMALE:
			contactInfoPtr->SetGenderType(imtaccount::CContactInfo::GT_FEMALE);
			break;
		}
	}

	return true;
}


} // namespace controlsgallerygql


