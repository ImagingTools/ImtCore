// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgui/CStandardLoginGuiComp.h>


// Qt includes
#include <QtGui/QKeyEvent>
#if QT_VERSION >= 0x050000
#include <QtWidgets/QInputDialog>
#else
#include <QtGui/QInputDialog>
#endif
#include <QtWidgets/QMessageBox>
#include <QtGui/QMovie>

// ImtCore includes
#include <imtauth/imtauth.h>
#include <imtauth/PasswordPolicyUtils.h>
#include <imtauthgui/PasswordRequirements.h>


namespace imtauthgui
{


// public methods

CStandardLoginGuiComp::CStandardLoginGuiComp()
	:m_loginObserver(*this),
	m_connectionObserver(*this),
	m_loginLog(*this),
	m_setSuPasswordThread(*this)
{
}


bool CStandardLoginGuiComp::eventFilter(QObject* watched, QEvent* event)
{
	if (m_loginCompPtr.IsValid()){
		bool isLogged = m_loginCompPtr->GetLoggedUser() != NULL;

		auto keyEventPtr = dynamic_cast<QKeyEvent*>(event);
		if (keyEventPtr != nullptr){
			int pressedKey = keyEventPtr->key();

			if ((pressedKey == Qt::Key_Return || pressedKey == Qt::Key_Enter)){
				if (!isLogged){
					on_LoginButton_clicked();
					return true;
				}
			}
		}
	}

	return BaseClass::eventFilter(watched, event);
}


// protected methods


// reimplemented (icomp::CComponentBase)

void CStandardLoginGuiComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	connect(&m_setupStatusThread, &QThread::finished, this, &CStandardLoginGuiComp::OnSetupStatusFinished, Qt::QueuedConnection);
	connect(&m_setSuPasswordThread, &QThread::finished, this, &CStandardLoginGuiComp::OnSetSuPasswordFinished, Qt::QueuedConnection);
}


void CStandardLoginGuiComp::OnComponentDestroyed()
{
	m_setupStatusThread.Cancel();
	m_setupStatusThread.wait();

	if (m_setSuPasswordThread.isRunning()){
		m_setSuPasswordThread.requestInterruption();
		m_setSuPasswordThread.quit();
		m_setSuPasswordThread.wait();
	}

	BaseClass::OnComponentDestroyed();
}


// reimplemented (iqtgui::CGuiComponentBase)

void CStandardLoginGuiComp::OnGuiShown()
{
	BaseClass::OnGuiShown();

	if (!UserEdit->text().isEmpty()){
		PasswordEdit->setFocus();
		PasswordEdit->setCursorPosition(0);
	}

	PasswordEdit->setText("");
	PasswordEdit->setStyleSheet("");
	PasswordLabel->setStyleSheet("");
	PasswordMessage->setText("");

	LoginMessage->setStyleSheet("font-weight: bold");
	LoginMessage_2->setStyleSheet("font-weight: bold");
	NoConnection->setStyleSheet("font-weight: bold; color: red");

	SetPasswordButton->setEnabled(false);

	on_SuPasswordEdit_textEdited("");

	if (LoadingLabel->movie() == nullptr) {
		constexpr int scaledSize = 50;
		auto* movie = new QMovie(":/Animation/Loading", "", LoadingLabel);
		movie->setScaledSize(QSize(scaledSize, scaledSize));
		LoadingLabel->setMovie(movie);
	}

	LoadingLabel->movie()->start();
	LoadingLabel->show();
}


void CStandardLoginGuiComp::OnGuiHidden()
{
	if (LoadingLabel->movie() != nullptr){
		LoadingLabel->movie()->stop();
	}

	BaseClass::OnGuiHidden();
}


void CStandardLoginGuiComp::OnGuiCreated()
{
	BaseClass::OnGuiCreated();

	connect(NoConnection, &QLabel::linkActivated, this, &CStandardLoginGuiComp::CheckSetupStatus);

	if (m_loginCompPtr.IsValid()){
		m_loginObserver.RegisterObject(m_loginCompPtr.GetPtr(), &CStandardLoginGuiComp::OnLoginUpdate);
	}

	StackedWidget->setCurrentIndex(US_USER_PASSWORD_LOGIN);
	if (m_connectionStatusProviderCompPtr.IsValid()){
		m_connectionObserver.RegisterObject(m_connectionStatusProviderCompPtr.GetPtr(), &CStandardLoginGuiComp::OnConnectionStatusChanged);
	}
}


void CStandardLoginGuiComp::OnGuiDestroyed()
{
	m_setupStatusThread.Cancel();
	// fix memory leak & eventually freezing after closing the gui
	if (LoadingLabel->movie() != nullptr) {
		LoadingLabel->movie()->stop();
	}

	m_loginObserver.UnregisterAllObjects();
	m_connectionObserver.UnregisterAllObjects();

	BaseClass::OnGuiDestroyed();
}


// reimplemented (iqtgui::TRestorableGuiWrap)

void CStandardLoginGuiComp::OnRestoreSettings(const QSettings& settings)
{
	QString lastUser = settings.value("LastUser").toString();
	bool isRememberMe = settings.value("RememberMe", false).toBool();
	QByteArray refreshToken = settings.value("RefreshToken").toByteArray();

	if (isRememberMe){
		UserEdit->setText(lastUser);
		
		// Try to login with refresh token if available
		if (TryRestoreSessionWithRefreshToken(lastUser, refreshToken)){
			// Successfully logged in with refresh token
			return;
		}
	}

	RememberMe->setChecked(isRememberMe);

	if (!lastUser.isEmpty()){
		PasswordEdit->setFocus();
		PasswordEdit->setCursorPosition(0);
	}
}


void CStandardLoginGuiComp::OnSaveSettings(QSettings& settings) const
{
	bool isRememberMe = RememberMe->isChecked();
	QString lastUser = UserEdit->text();

	settings.setValue("RememberMe", isRememberMe);
	settings.setValue("LastUser", lastUser);
	
	// Save refresh token only if "Remember me" is checked
	SaveRefreshTokenIfRememberMe(settings);
	
	// Clear refresh token if "Remember me" is not checked
	ClearRefreshTokenIfNeeded(settings);
}


// private slots

void CStandardLoginGuiComp::on_LoginButton_clicked()
{
	PasswordEdit->setFocus();

	if (m_loginCompPtr.IsValid()){
		QString userName = UserEdit->text();
		QString password = PasswordEdit->text();
		if (m_loginCompPtr->Login(userName, password)){
			if (!RememberMe->isChecked()){
				UserEdit->setText("");
			}
		}
		else{
			PasswordEdit->setStyleSheet("border-color: red; color: red");
			PasswordLabel->setStyleSheet("color: red");
			PasswordMessage->setStyleSheet("color: red");
			PasswordMessage->setText(tr("Login failed"));
		}
	}
}


void CStandardLoginGuiComp::on_SetPasswordButton_clicked()
{
	if (m_superuserControllerCompPtr.IsValid() && m_setupStatusThread.BeginCreation()){
		StackedWidget->setCurrentIndex(US_WAIT_INDICATOR);

		QString password = SuPasswordEdit->text();
		QByteArray setupToken = m_isSetupTokenInputRequired ? SetupTokenEdit->text().trimmed().toUtf8() : QByteArray();

		m_setSuPasswordThread.Start(password.toUtf8(), setupToken);
	}
}


void CStandardLoginGuiComp::on_PasswordEdit_textEdited(const QString&/*text*/)
{
	PasswordEdit->setStyleSheet("");
	PasswordLabel->setStyleSheet("");
	PasswordMessage->setText("");
}


void CStandardLoginGuiComp::on_SuPasswordEdit_textEdited(const QString& /*text*/)
{
	SuPasswordEdit->setStyleSheet("");

	CheckSuPassword();
}


void CStandardLoginGuiComp::on_SuConfirmPasswordEdit_textEdited(const QString& /*text*/)
{
	CheckSuPassword();
}


void CStandardLoginGuiComp::on_SetupTokenEdit_textEdited(const QString& /*text*/)
{
	CheckSuPassword();
}


void CStandardLoginGuiComp::OnSetSuPasswordFinished()
{
	const bool checkAfterCreation = m_setupStatusThread.EndCreation();
	if (!IsGuiCreated() || StackedWidget->currentIndex() == US_NO_CONNECTION_TO_SERVER){
		return;
	}

	if (checkAfterCreation){
		CheckSetupStatus();

		return;
	}

	SetSuPasswordThread::ThreadState state = m_setSuPasswordThread.GetState();
	if (state == SetSuPasswordThread::ThreadState::TS_OK){
		StackedWidget->setCurrentIndex(US_USER_PASSWORD_LOGIN);
	}
	else if (state == SetSuPasswordThread::ThreadState::TS_FAILED){
		StackedWidget->setCurrentIndex(US_ENTER_SU_PASSWORD);

		// The message of the server tells, for example, that the setup token is wrong
		QString errorMessage = m_setSuPasswordThread.GetErrorMessage();
		if (errorMessage.isEmpty()){
			errorMessage = tr("Password for the super user could not be set");
		}

		QMessageBox::critical(GetWidget(), tr("User Management"), errorMessage, QMessageBox::Close);
	}
}


// private methods

void CStandardLoginGuiComp::OnLoginUpdate(
		const istd::IChangeable::ChangeSet& /*changeSet*/,
		const iauth::ILogin* /*objectPtr*/)
{
	UpdateLoginButtonsState();
}


void CStandardLoginGuiComp::OnConnectionStatusChanged(
			const istd::IChangeable::ChangeSet& /*changeSet*/,
			const imtcom::IConnectionStatusProvider* objectPtr)
{
	if (objectPtr != nullptr){
		imtcom::IConnectionStatusProvider::ConnectionStatus connectionStatus = objectPtr->GetConnectionStatus();
		if (connectionStatus == imtcom::IConnectionStatusProvider::CS_CONNECTED){
			CheckSetupStatus();
		}
		else if (connectionStatus == imtcom::IConnectionStatusProvider::CS_DISCONNECTED){
			m_setupStatusThread.Cancel();
			NoConnection->setText(tr("No connection to the server"));
			StackedWidget->setCurrentIndex(US_NO_CONNECTION_TO_SERVER);
		}
	}
}


void CStandardLoginGuiComp::UpdateLoginButtonsState()
{
	bool isLogged = true;
	if (m_loginCompPtr.IsValid()){
		isLogged = m_loginCompPtr->GetLoggedUser() != nullptr;
	}

	UserEdit->setEnabled(!isLogged);
	PasswordEdit->setEnabled(!isLogged);
	UserEdit->setEnabled(!isLogged);
	LoginButton->setEnabled(!isLogged);
}


void CStandardLoginGuiComp::CheckSuPassword()
{
	QString password = SuPasswordEdit->text();
	QString confirmPassword = SuConfirmPasswordEdit->text();

	// Checked here only to tell the user early: the server checks the password again
	QStringList violatedRuleIds = imtauth::GetViolatedStrengthRules(m_passwordRules, imtauth::s_superuserLogin, password);

	QString requirementsText = PasswordRequirements::GetRequirementsText(m_passwordRules, password.isEmpty() ? nullptr : &violatedRuleIds);
	SuPasswordRequirements->setText(requirementsText);
	SuPasswordRequirements->setVisible(!requirementsText.isEmpty());

	QString message;
	if (password.isEmpty()){
		message = tr("Please enter a non-empty password");
	}
	else if (!violatedRuleIds.isEmpty()){
		message = tr("The password does not meet the requirements");
	}
	else if (password != confirmPassword){
		message = tr("Password doesn't match");
	}
	else if (m_isSetupTokenInputRequired && SetupTokenEdit->text().trimmed().isEmpty()){
		message = tr("Please enter the setup token");
	}

	SuPasswordMessage->setStyleSheet(message.isEmpty() ? "" : "color: red");
	SuPasswordMessage->setText(message);

	SetPasswordButton->setEnabled(message.isEmpty());
}


void CStandardLoginGuiComp::CheckSetupStatus()
{
	if (m_superuserProviderCompPtr.IsValid()){
		StackedWidget->setCurrentIndex(US_WAIT_INDICATOR);
		m_setupStatusThread.Check(
					*m_superuserProviderCompPtr.GetPtr(),
					m_superuserSetupCompPtr.IsValid() ? m_superuserSetupCompPtr.GetPtr() : nullptr,
					m_passwordPolicyCompPtr.IsValid() ? m_passwordPolicyCompPtr.GetPtr() : nullptr);
	}
}


void CStandardLoginGuiComp::OnSetupStatusFinished()
{
	using Status = CSetupStatusThread::Status;
	Status status;
	QString message;
	if (!m_setupStatusThread.TakeResult(status, message, m_passwordRules)){
		return;
	}

	if (status == Status::Error){
		if (message.isEmpty()){
			message = tr("Cannot check the superuser status");
		}

		NoConnection->setText(message.toHtmlEscaped() + QStringLiteral("<br/><a href='retry'>") + tr("Retry").toHtmlEscaped() + QStringLiteral("</a>"));
		StackedWidget->setCurrentIndex(US_NO_CONNECTION_TO_SERVER);

		return;
	}

	if (status == Status::ExistingUser){
		StackedWidget->setCurrentIndex(US_USER_PASSWORD_LOGIN);

		return;
	}

	m_isSetupTokenInputRequired = status == Status::InputRequired;
	SetupTokenLabel->setVisible(m_isSetupTokenInputRequired);
	SetupTokenEdit->setVisible(m_isSetupTokenInputRequired);
	CheckSuPassword();
	StackedWidget->setCurrentIndex(US_ENTER_SU_PASSWORD);
}


void CStandardLoginGuiComp::ShowLoadingPage()
{
}


bool CStandardLoginGuiComp::TryRestoreSessionWithRefreshToken(const QString& /*userName*/, const QByteArray& /*refreshToken*/)
{
	return false;
}


void CStandardLoginGuiComp::SaveRefreshTokenIfRememberMe(QSettings& /*settings*/) const
{
}


void CStandardLoginGuiComp::ClearRefreshTokenIfNeeded(QSettings& settings) const
{
	bool isRememberMe = RememberMe->isChecked();
	
	if (!isRememberMe){
		settings.remove("RefreshToken");
	}
}


// public methods of embedded class LoginLog

CStandardLoginGuiComp::LoginLog::LoginLog(CStandardLoginGuiComp& parent)
	:m_parent(parent)
{
}


// reimplemented (ilog::IMessageConsumer)

bool CStandardLoginGuiComp::LoginLog::IsMessageSupported(int /*messageCategory*/, int /*messageId*/, const istd::IInformationProvider* /*messagePtr*/) const
{
	return true;
}


void CStandardLoginGuiComp::LoginLog::AddMessage(const MessagePtr& messagePtr)
{
	Q_ASSERT(messagePtr.IsValid());

	if (messagePtr.IsValid()){
		QString loginMessage = messagePtr->GetInformationDescription();
	}
}


// public methods of the embedded class SetSuPasswordThread

CStandardLoginGuiComp::SetSuPasswordThread::SetSuPasswordThread(CStandardLoginGuiComp& parent)
	:m_parent(parent),
	  m_state(TS_UNKNOWN)
{
}


void CStandardLoginGuiComp::SetSuPasswordThread::Start(const QByteArray& suPassword, const QByteArray& setupToken)
{
	m_suPassword = suPassword;
	m_setupToken = setupToken;
	m_errorMessage.clear();

	QThread::start();
}


CStandardLoginGuiComp::SetSuPasswordThread::ThreadState CStandardLoginGuiComp::SetSuPasswordThread::GetState()
{
	return m_state;
}


QString CStandardLoginGuiComp::SetSuPasswordThread::GetErrorMessage() const
{
	return m_errorMessage;
}


// protected methods of the embedded class SetSuPasswordThread

// reimplemented (QThread)

void CStandardLoginGuiComp::SetSuPasswordThread::run()
{
	bool isCreated = false;
	if (m_parent.m_superuserSetupCompPtr.IsValid()){
		isCreated = m_parent.m_superuserSetupCompPtr->CreateSuperuser(m_suPassword, m_setupToken, m_errorMessage);
	}
	else if (m_parent.m_superuserControllerCompPtr.IsValid()){
		isCreated = m_parent.m_superuserControllerCompPtr->SetSuperuserPassword(m_suPassword);
	}
	else{
		return;
	}

	m_state = isCreated ? TS_OK : TS_FAILED;
}


} // namespace imtauthgui


