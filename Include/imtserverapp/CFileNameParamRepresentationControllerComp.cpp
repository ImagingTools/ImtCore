// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CFileNameParamRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// Qt includes
#include <QtCore/QDir>

// ACF includes
#include <ifile/CFileNameParam.h>


namespace imtserverapp
{


// protected methods

// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CFileNameParam>)

QByteArray CFileNameParamRepresentationControllerComp::GetTypeId() const
{
	return QByteArrayLiteral("FileNameParam");
}


bool CFileNameParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	const ifile::IFileNameParam* fileNameParamPtr = dynamic_cast<const ifile::IFileNameParam*>(&dataModel);

	return fileNameParamPtr != nullptr;
}


bool CFileNameParamRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CFileNameParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const ifile::IFileNameParam* fileNameParamPtr = dynamic_cast<const ifile::IFileNameParam*>(&dataModel);
	Q_ASSERT(fileNameParamPtr != nullptr);
	if (fileNameParamPtr == nullptr){
		return false;
	}

	QString path = fileNameParamPtr->GetPath();
	sdlRepresentation.path = path;

	int type = fileNameParamPtr->GetPathType();
	sdlRepresentation.pathType = type;

	return true;
}


bool CFileNameParamRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CFileNameParam& sdlRepresentation) const
{
	ifile::IFileNameParam* fileNameParamPtr = dynamic_cast<ifile::IFileNameParam*>(&dataModel);
	Q_ASSERT(fileNameParamPtr != nullptr);
	if (fileNameParamPtr == nullptr){
		return false;
	}

	if (!sdlRepresentation.path){
		return true;
	}

	const QString path = *sdlRepresentation.path;

	// SetPath() cannot refuse a path: a model checking it (e.g. imtsettings::CScriptedFileNameParamComp, whose
	// schema may refuse a path out of the data folder) refuses it in CopyFrom(). Strict: the copy by the archive of
	// a model component (iser::TCopySerializedWrap) would else take the place of a refusal
	ifile::CFileNameParam sourcePath;
	sourcePath.SetPath(path);
	if (dataModel.CopyFrom(sourcePath, istd::IChangeable::CM_STRICT)){
		return true;
	}

	// A model copying only from its own type: the path is refused if it is not taken
	const QString previousPath = fileNameParamPtr->GetPath();
	fileNameParamPtr->SetPath(path);

	return !IsSamePath(fileNameParamPtr->GetPath(), previousPath) || IsSamePath(path, previousPath);
}


// private static methods

bool CFileNameParamRepresentationControllerComp::IsSamePath(const QString& first, const QString& second)
{
#ifdef Q_OS_WIN
	const Qt::CaseSensitivity caseSensitivity = Qt::CaseInsensitive;
#else
	const Qt::CaseSensitivity caseSensitivity = Qt::CaseSensitive;
#endif

	return QDir::cleanPath(QDir::fromNativeSeparators(first)).compare(QDir::cleanPath(QDir::fromNativeSeparators(second)), caseSensitivity) == 0;
}


} // namespace imtserverapp


