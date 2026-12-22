// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
// STL includes
#include <iostream>
#include <string>

// Qt includes
#include <QtCore/QCommandLineParser>
#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>

#if defined(Q_OS_WIN)
// Windows includes
#include <windows.h>
#else
// POSIX includes
#include <termios.h>
#include <unistd.h>
#endif

// OpenSSL includes
#include <openssl/crypto.h>

// ACF includes
#include <ifile/IFileNameParam.h>

// ImtCore includes
#include <imtcrypt/ISecretStore.h>
#include <imtcrypt/ISecretStoreMaintenance.h>
#include <GeneratedFiles/SecretStoreTool/CSecretStoreTool.h>


namespace
{


// All output goes through the wide streams: the console log of ACF uses them, and a narrow stream on the same
// file would print nothing after it


void Wipe(QByteArray& data)
{
	if (!data.isEmpty()){
		OPENSSL_cleanse(data.data(), size_t(data.size()));
	}

	data.clear();
}


void Wipe(std::string& data)
{
	if (!data.empty()){
		OPENSSL_cleanse(&data[0], data.size());
	}

	data.clear();
}


bool IsInputTerminal()
{
#if defined(Q_OS_WIN)
	DWORD mode = 0;

	return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode) != 0;
#else
	return isatty(STDIN_FILENO) != 0;
#endif
}


/**
	One line from standard input; on a terminal without echo.
*/
QByteArray ReadLine(const char* prompt, bool isHidden)
{
	const bool isTerminal = IsInputTerminal();
	if (isTerminal){
		std::wcerr << prompt << std::flush;
	}

#if defined(Q_OS_WIN)
	HANDLE inputHandle = GetStdHandle(STD_INPUT_HANDLE);
	DWORD oldMode = 0;
	const bool isEchoChanged = isTerminal && isHidden && GetConsoleMode(inputHandle, &oldMode) && SetConsoleMode(inputHandle, oldMode & ~DWORD(ENABLE_ECHO_INPUT));
#else
	termios oldSettings;
	bool isEchoChanged = false;
	if (isTerminal && isHidden && tcgetattr(STDIN_FILENO, &oldSettings) == 0){
		termios newSettings = oldSettings;
		newSettings.c_lflag &= ~tcflag_t(ECHO);
		isEchoChanged = tcsetattr(STDIN_FILENO, TCSAFLUSH, &newSettings) == 0;
	}
#endif

	std::string line;
	std::getline(std::cin, line);

#if defined(Q_OS_WIN)
	if (isEchoChanged){
		SetConsoleMode(inputHandle, oldMode);
	}
#else
	if (isEchoChanged){
		tcsetattr(STDIN_FILENO, TCSAFLUSH, &oldSettings);
	}
#endif

	if (isTerminal && isHidden){
		std::wcerr << std::endl;
	}

	if (!line.empty() && line[line.size() - 1] == '\r'){
		line.erase(line.size() - 1);
	}

	QByteArray retVal(line.data(), int(line.size()));
	Wipe(line);

	return retVal;
}


QByteArray ReadNewPassphrase()
{
	QByteArray passphrase = ReadLine("Passphrase of the recovery file: ", true);
	if (IsInputTerminal()){
		QByteArray repeated = ReadLine("Repeat the passphrase: ", true);
		const bool isSame = repeated == passphrase;
		Wipe(repeated);
		if (!isSame){
			Wipe(passphrase);
			std::wcerr << "The passphrases differ." << std::endl;
		}
	}

	return passphrase;
}


int PrintStatus(const imtcrypt::ISecretStoreMaintenance& maintenance)
{
	const imtcrypt::ISecretStoreMaintenance::Status status = maintenance.GetStatus();
	std::wcout << "Store readable:   " << (status.isReadable ? "yes" : "no") << std::endl;
	std::wcout << "Secrets:          " << status.secretCount << std::endl;
	std::wcout << "Key protection:   " << status.keyProtection.toStdWString() << std::endl;
	const QString keyText = status.isKeyAvailable ? QString::fromLatin1(status.keyId) : (status.isKeyMissing ? QStringLiteral("missing") : QStringLiteral("not available"));
	std::wcout << "Master key:       " << keyText.toStdWString() << std::endl;
	if (!status.foreignKeyIds.isEmpty()){
		std::wcout << "Other master keys: " << QString::fromLatin1(status.foreignKeyIds.join(", ")).toStdWString() << std::endl;
	}

	if (!status.problem.isEmpty()){
		std::wcout << "Problem:          " << status.problem.toStdWString() << std::endl;

		return 2;
	}

	return 0;
}


} // namespace


int main(int argc, char* argv[])
{
	QCoreApplication application(argc, argv);
	QCoreApplication::setApplicationName(QStringLiteral("SecretStoreTool"));

	QCommandLineParser parser;
	parser.setApplicationDescription(QStringLiteral(
				"Administration of an ImtCore secret store.\n\n"
				"Commands:\n"
				"  status                  State of the store and its master key\n"
				"  list                    Names of the stored secrets\n"
				"  set <name>              Store a secret; the value is read from standard input\n"
				"  remove <name>           Remove a secret\n"
				"  export-recovery <file>  Write a recovery file of the master key (passphrase from standard input)\n"
				"  import-recovery <file>  Restore the master key from a recovery file (passphrase from standard input)\n"
				"  rotate                  Replace the master key and wrap all secrets again\n\n"
				"Run the tool as the account of the service, so it uses the same master key."));
	parser.addHelpOption();
	const QCommandLineOption storeOption(QStringList() << "s" << "store", QStringLiteral("Store file of the service."), QStringLiteral("file"));
	const QCommandLineOption keyFileOption(QStringList() << "k" << "key-file", QStringLiteral("Key file of the service (Windows; Linux without a systemd credential)."), QStringLiteral("file"));
	parser.addOption(storeOption);
	parser.addOption(keyFileOption);
	parser.addPositionalArgument(QStringLiteral("command"), QStringLiteral("status, list, set, remove, export-recovery, import-recovery or rotate"));
	parser.addPositionalArgument(QStringLiteral("argument"), QStringLiteral("Name of the secret or path of the recovery file"));
	parser.process(application);

	const QStringList arguments = parser.positionalArguments();
	if (arguments.isEmpty() || !parser.isSet(storeOption)){
		parser.showHelp(1);
	}

	const QString command = arguments.at(0);
	const QString argument = arguments.size() > 1 ? arguments.at(1) : QString();
	const bool needsArgument = command == "set" || command == "remove" || command == "export-recovery" || command == "import-recovery";
	if (needsArgument && argument.isEmpty()){
		std::wcerr << "The command " << command.toStdWString() << " needs an argument." << std::endl;

		return 1;
	}

	CSecretStoreTool instance;

	ifile::IFileNameParam* storeFilePtr = instance.GetInterface<ifile::IFileNameParam>("StoreFile");
	ifile::IFileNameParam* keyFilePtr = instance.GetInterface<ifile::IFileNameParam>("KeyFile");
	imtcrypt::ISecretStore* storePtr = instance.GetInterface<imtcrypt::ISecretStore>();
	imtcrypt::ISecretStoreMaintenance* maintenancePtr = instance.GetInterface<imtcrypt::ISecretStoreMaintenance>();
	if (storeFilePtr == nullptr || keyFilePtr == nullptr || storePtr == nullptr || maintenancePtr == nullptr){
		std::wcerr << "Component configuration failed" << std::endl;

		return -1;
	}

	storeFilePtr->SetPath(QFileInfo(parser.value(storeOption)).absoluteFilePath());
	if (parser.isSet(keyFileOption)){
		keyFilePtr->SetPath(QFileInfo(parser.value(keyFileOption)).absoluteFilePath());
	}

	if (command == "status"){
		return PrintStatus(*maintenancePtr);
	}

	if (command == "list"){
		bool isRead = false;
		const QByteArrayList names = storePtr->GetSecretNames(&isRead);
		if (!isRead){
			std::wcerr << "The store cannot be read." << std::endl;

			return 2;
		}

		for (const QByteArray& name : names){
			std::wcout << QString::fromLatin1(name).toStdWString() << std::endl;
		}

		return 0;
	}

	if (command == "set"){
		QByteArray value = ReadLine("Value: ", true);
		const bool isStored = storePtr->SetSecret(argument.toUtf8(), value);
		Wipe(value);

		return isStored ? 0 : 2;
	}

	if (command == "remove"){
		return storePtr->RemoveSecret(argument.toUtf8()) ? 0 : 2;
	}

	if (command == "export-recovery"){
		if (QFile::exists(argument)){
			std::wcerr << "The file exists already." << std::endl;

			return 1;
		}

		QByteArray passphrase = ReadNewPassphrase();
		if (passphrase.isEmpty()){
			return 1;
		}

		QByteArray document;
		QString errorMessage;
		const bool isExported = maintenancePtr->ExportRecovery(passphrase, document, errorMessage);
		Wipe(passphrase);
		if (!isExported){
			std::wcerr << errorMessage.toStdWString() << std::endl;

			return 2;
		}

		QSaveFile file(argument);
		if (!file.open(QIODevice::WriteOnly)){
			std::wcerr << "Unable to write the recovery file." << std::endl;

			return 2;
		}

		file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
		if (file.write(document) != document.size() || !file.commit()){
			std::wcerr << "Unable to write the recovery file." << std::endl;

			return 2;
		}

		std::wcout << "Recovery file written. Keep it offline and the passphrase apart from it." << std::endl;

		return 0;
	}

	if (command == "import-recovery"){
		QFile file(argument);
		if (!file.open(QIODevice::ReadOnly)){
			std::wcerr << "Unable to read the recovery file." << std::endl;

			return 1;
		}

		const QByteArray document = file.read(64 * 1024);
		file.close();

		QByteArray passphrase = ReadLine("Passphrase of the recovery file: ", true);
		QString errorMessage;
		const bool isImported = maintenancePtr->ImportRecovery(document, passphrase, errorMessage);
		Wipe(passphrase);
		if (!isImported){
			std::wcerr << errorMessage.toStdWString() << std::endl;

			return 2;
		}

		std::wcout << "Master key restored." << std::endl;

		return PrintStatus(*maintenancePtr);
	}

	if (command == "rotate"){
		QByteArray newKeyId;
		QString errorMessage;
		if (!maintenancePtr->RotateMasterKey(newKeyId, errorMessage)){
			std::wcerr << errorMessage.toStdWString() << std::endl;

			return 2;
		}

		std::wcout << "New master key " << QString::fromLatin1(newKeyId).toStdWString() << ". Export a new recovery file now; the old one is of no use." << std::endl;

		return 0;
	}

	std::wcerr << "Unknown command " << command.toStdWString() << std::endl;

	return 1;
}


