// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CJwtSessionControllerComp.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QCryptographicHash>
#include <QtCore/QFileInfo>
#include <QtCore/QMessageAuthenticationCode>
#include <QtCore/QMutexLocker>

// ACF includes
#include <ilog/CMessageContainer.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtcol/CObjectIdFilter.h>
#include <imtauth/ISession.h>
#include <imtauth/SecurityAudit.h>
#include <imtauth/imtauth.h>


namespace imtauth
{


// protected methods

// reimplemented (imtauth::IJwtSessionController)

bool CJwtSessionControllerComp::ValidateSession(const QByteArray& sessionId, bool* isCheckedPtr) const
{
	if (isCheckedPtr != nullptr){
		*isCheckedPtr = false;
	}

	ISessionSharedPtr sessionInfoPtr = GetSession(sessionId);
	if (!sessionInfoPtr.IsValid()){
		// Only a session the collection reports as absent is gone; a collection may ignore the filter
		if (isCheckedPtr != nullptr && m_sessionCollectionCompPtr.IsValid()){
			imtcol::CObjectIdFilter objectIdFilter;
			objectIdFilter.SetObjectIds({sessionId});

			iprm::CParamsSet filterParams;
			filterParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

			ilog::CMessageContainer readErrors;
			const imtbase::ICollectionInfo::Ids ids = m_sessionCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
			*isCheckedPtr = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR && !ids.contains(sessionId);
		}

		return false;
	}

	QDateTime currentDate = QDateTime::currentDateTimeUtc();
	QDateTime expirationDate = sessionInfoPtr->GetExpirationDate();
	if (isCheckedPtr != nullptr){
		*isCheckedPtr = true;
	}

	return currentDate < expirationDate;
}


imtauth::IJwtSessionController::JwtState CJwtSessionControllerComp::ValidateJwt(const QByteArray& token) const
{
	QByteArrayList parts = token.split('.');
	if (parts.size() != 3){
		SendWarningMessage(0, QStringLiteral("JWT rejected: malformed token, expected 3 dot-separated parts, got %1")
								.arg(parts.size()), "CJwtSessionControllerComp");
		return imtauth::IJwtSessionController::JS_INVALID;
	}

	QByteArray headerBase64 = parts[0];
	QByteArray payloadBase64 = parts[1];
	QByteArray signatureBase64 = parts[2];

	// The configured signer is always HS256; the untrusted header cannot choose another algorithm.
	if (JsonObjectFromBase64(headerBase64).value(QStringLiteral("alg")).toString() != QStringLiteral("HS256")){
		return imtauth::IJwtSessionController::JS_INVALID;
	}

	const QByteArray expectedSignature = CreateSignature(headerBase64, payloadBase64);
	if (expectedSignature.isEmpty() || signatureBase64.size() != expectedSignature.size()){
		return imtauth::IJwtSessionController::JS_INVALID;
	}

	// Do not return early according to the first differing byte.
	unsigned char difference = 0;
	for (qsizetype i = 0; i < expectedSignature.size(); ++i){
		difference |= static_cast<unsigned char>(signatureBase64.at(i) ^ expectedSignature.at(i));
	}
	if (difference != 0){
		SendWarningMessage(0, "JWT rejected: signature mismatch (forged/tampered token or secret-key rotation)", "CJwtSessionControllerComp");
		return imtauth::IJwtSessionController::JS_INVALID;
	}

	QJsonObject payloadObj = JsonObjectFromBase64(payloadBase64);
	if (!payloadObj.contains("exp") || !payloadObj.contains("sessionId")){
		SendWarningMessage(0, QStringLiteral("JWT rejected: payload is missing required claim(s), has 'exp': %1, has 'sessionId': %2")
								.arg(payloadObj.contains("exp") ? "yes" : "no")
								.arg(payloadObj.contains("sessionId") ? "yes" : "no"), "CJwtSessionControllerComp");
		return imtauth::IJwtSessionController::JS_INVALID;
	}

	QByteArray sessionId = payloadObj["sessionId"].toString().toUtf8();

	// Check the token's own expiration before touching the session store. A
	// token that is expired by time must be reported as JS_EXPIRED regardless
	// of whether its session record still exists, so the client is told to
	// refresh rather than told the token is permanently invalid.
	// Use toDouble (not toInt): toInt() truncates and returns 0 outside 32-bit.
	const qint64 exp = static_cast<qint64>(payloadObj.value(QStringLiteral("exp")).toDouble());
	const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
	if (exp < nowSecs){
		SendWarningMessage(0, QStringLiteral("JWT rejected: token expired by time, exp = %1 (now = %2, age = %3s) for session-ID '%4'")
								.arg(exp)
								.arg(nowSecs)
								.arg(nowSecs - exp)
								.arg(sessionId), "CJwtSessionControllerComp");
		return imtauth::IJwtSessionController::JS_EXPIRED;
	}

	// Read-only check: a missing or expired session is reported as JS_EXPIRED
	// (prompting the client to refresh) rather than removed here. Deleting the
	// session as a side-effect of validation would destroy the refresh token
	// along with it, making it impossible for the client to recover; session
	// cleanup belongs to RefreshToken()/a maintenance task, not to validation.
	//
	bool isChecked = false;
	if (!ValidateSession(sessionId, &isChecked)){
		SendWarningMessage(0, isChecked ? QStringLiteral("JWT rejected: session absent or expired")
					: QStringLiteral("JWT validation unavailable: session could not be checked"), "CJwtSessionControllerComp");
		return isChecked ? JS_EXPIRED : JS_NONE;
	}

	return imtauth::IJwtSessionController::JS_OK;
}


bool CJwtSessionControllerComp::RefreshToken(
			const QByteArray& refreshToken,
			imtauth::IJwtSessionController::UserSession& userSession) const
{
	if (!m_sessionCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'SessionCollection' was not set", "CJwtSessionControllerComp");
		return false;
	}

	// Serialize rotation: two concurrent refresh calls for the same session
	// (e.g. several requests failing with an expired token at once) must not
	// race on the same session record.
	QMutexLocker refreshLocker(&m_refreshMutex);

	QByteArray sessionId = GetSessionIdByRefreshToken(refreshToken);
	if (sessionId.isEmpty()){
		HandleRotatedTokenReuse(refreshToken, userSession.productId);

		SendWarningMessage(0, "Refresh rejected: no session found for the given refresh token (unknown, already rotated, or already used once)",
								"CJwtSessionControllerComp");
		return false;
	}

	ISessionSharedPtr sessionInfoPtr = GetSession(sessionId);
	if (!sessionInfoPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("Refresh rejected: session-ID '%1' resolved from the refresh token but the session record is gone (race with cleanup?)")
								.arg(sessionId), "CJwtSessionControllerComp");
		return false;
	}

	// A session opened through the server of a product is refreshed only through it
	if (sessionInfoPtr->GetProductId() != userSession.productId){
		SendWarningMessage(0, QStringLiteral("Refresh rejected: session '%1' belongs to the server of '%2', the request came from '%3'")
								.arg(QString::fromUtf8(sessionId), QString::fromUtf8(sessionInfoPtr->GetProductId()), QString::fromUtf8(userSession.productId)),
								"CJwtSessionControllerComp");
		return false;
	}

	QDateTime currentDate = QDateTime::currentDateTimeUtc();
	if (currentDate >= sessionInfoPtr->GetExpirationDate()){
		// The session itself has expired (the user has been away longer than
		// RefreshTokenLifetime) - refuse to rotate it and clean it up.
		SendWarningMessage(0, QStringLiteral("Refresh rejected: session '%1' expired at %2 - the user was away longer than "
								"RefreshTokenLifetime; removing the dead session")
								.arg(sessionId, sessionInfoPtr->GetExpirationDate().toString(Qt::ISODate)),
								"CJwtSessionControllerComp");
		if (!RemoveSession(sessionId)){
			SendWarningMessage(0, QStringLiteral("Unable to remove expired session '%1'").arg(sessionId), "CJwtSessionControllerComp");
		}
		else{
			ReportSessionEnded(*sessionInfoPtr, SessionEndReasons::s_expired);
		}

		return false;
	}

	istd::TUniqueInterfacePtr<imtauth::ISession> clonedSessionInfo;
	clonedSessionInfo.MoveCastedPtr(sessionInfoPtr->CloneMe());
	if (!clonedSessionInfo.IsValid()){
		SendErrorMessage(0, QStringLiteral("Unable to clone session '%1' for rotation").arg(sessionId), "CJwtSessionControllerComp");
		return false;
	}

	QByteArray newRefreshToken = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	clonedSessionInfo->SetToken(newRefreshToken);

	// Sliding expiration: an actively-used session keeps getting extended
	// instead of dying exactly RefreshTokenLifetime after the original login.
	clonedSessionInfo->SetExpirationDate(currentDate.addSecs(GetRefreshTokenLifetime()));

	// Update the session record in place (same session-ID) instead of
	// remove-then-insert. This means any JWT already issued for this session -
	// including ones still in flight from concurrent requests, or the JWT the
	// client is about to discard - keeps validating for the remainder of its
	// own lifetime, instead of being invalidated the instant a refresh happens.
	if (!m_sessionCollectionCompPtr->SetObjectData(sessionId, *clonedSessionInfo.GetPtr())){
		SendErrorMessage(0, QStringLiteral("Unable to update session in collection"), "CJwtSessionControllerComp");
		return false;
	}

	QByteArray userId = sessionInfoPtr->GetUserId();

	QByteArray jwt = GenerateJwt(sessionId, userId, sessionInfoPtr->GetTenantId(), sessionInfoPtr->GetProductId());
	if (jwt.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Unable to refresh session for user '%1'. Error: JWT is invalid").arg(userId), "CJwtSessionControllerComp");
		return false;
	}

	RememberRotatedToken(refreshToken, newRefreshToken, sessionId, clonedSessionInfo->GetExpirationDate().toMSecsSinceEpoch());

	userSession.accessToken = jwt;
	userSession.refreshToken = newRefreshToken;
	userSession.userId = userId;
	userSession.tenantId = sessionInfoPtr->GetTenantId();

	return true;
}


bool CJwtSessionControllerComp::CreateNewSession(
			const QByteArray& userId,
			const QByteArray& tenantId,
			imtauth::IJwtSessionController::UserSession& userSession) const
{
	if (!m_sessionFactoryCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'SessionFactory' was not set", "CJwtSessionControllerComp");
		return false;
	}

	imtauth::ISessionUniquePtr sessionInfoPtr = m_sessionFactoryCompPtr.CreateInstance();

	QDateTime creationDate = QDateTime::currentDateTimeUtc();
	sessionInfoPtr->SetCreationDate(creationDate);

	QDateTime expirationDate = creationDate.addSecs(GetRefreshTokenLifetime());
	sessionInfoPtr->SetExpirationDate(expirationDate);

	sessionInfoPtr->SetUserId(userId);
	sessionInfoPtr->SetTenantId(tenantId);
	sessionInfoPtr->SetProductId(userSession.productId);

	QByteArray refreshToken = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	sessionInfoPtr->SetToken(refreshToken);

	QByteArray sessionId = InsertNewSession(*sessionInfoPtr.GetPtr());
	if (sessionId.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Unable to insert session into collection"), "CJwtSessionControllerComp");
		return false;
	}

	userSession.userId = userId;
	userSession.tenantId = tenantId;

	QByteArray jwt = GenerateJwt(sessionId, userId, tenantId, userSession.productId);
	if (jwt.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Unable to create a new session for user '%1'. Error: JWT is invalid").arg(userId), "CJwtSessionControllerComp");
		return false;
	}

	userSession.accessToken = jwt;
	userSession.refreshToken = refreshToken;

	return true;
}


ISessionSharedPtr CJwtSessionControllerComp::GetSession(const QByteArray& sessionId) const
{
	if (!m_sessionCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'SessionCollection' was not set", "CJwtSessionControllerComp");
		return nullptr;
	}

	ISessionSharedPtr sessionInfoPtr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_sessionCollectionCompPtr->GetObjectData(sessionId, dataPtr)){
		sessionInfoPtr.SetCastedPtr<istd::IChangeable>(dataPtr);
	}

	return sessionInfoPtr;
}


bool CJwtSessionControllerComp::RemoveSession(const QByteArray& sessionId) const
{
	if (!m_sessionCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'SessionCollection' was not set", "CJwtSessionControllerComp");
		return false;
	}

	if (sessionId.isEmpty()){
		return false;
	}

	imtbase::ICollectionInfo::Ids elementIds;
	elementIds << sessionId;

	return m_sessionCollectionCompPtr->RemoveElements(elementIds);
}


QByteArray CJwtSessionControllerComp::GetUserFromJwt(const QByteArray& jwt) const
{
	QByteArrayList parts = jwt.split('.');
	if (parts.size() != 3){
		return QByteArray();
	}

	QByteArray payloadBase64 = parts[1];

	QJsonObject payloadObj = JsonObjectFromBase64(payloadBase64);
	if (!payloadObj.contains("userId")){
		return QByteArray();
	}

	QString userId = payloadObj["userId"].toString();

	return userId.toUtf8();
}


QByteArray CJwtSessionControllerComp::GetSessionFromJwt(const QByteArray& jwt) const
{
	QByteArrayList parts = jwt.split('.');
	if (parts.size() != 3){
		return QByteArray();
	}

	QByteArray payloadBase64 = parts[1];

	QJsonObject payloadObj = JsonObjectFromBase64(payloadBase64);
	if (!payloadObj.contains("sessionId")){
		return QByteArray();
	}

	QString sessionId = payloadObj["sessionId"].toString();

	return sessionId.toUtf8();
}


QByteArray CJwtSessionControllerComp::GetTenantFromJwt(const QByteArray& jwt) const
{
	QByteArrayList parts = jwt.split('.');
	if (parts.size() != 3){
		return QByteArray();
	}

	QByteArray payloadBase64 = parts[1];

	QJsonObject payloadObj = JsonObjectFromBase64(payloadBase64);
	if (!payloadObj.contains("tenantId")){
		return QByteArray();
	}

	QString tenantId = payloadObj["tenantId"].toString();

	return tenantId.toUtf8();
}


// private methods

QByteArray CJwtSessionControllerComp::JsonObjectToBase64(const QJsonObject& object) const
{
	return QJsonDocument(object).toJson(QJsonDocument::Compact)
				.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}


QJsonObject CJwtSessionControllerComp::JsonObjectFromBase64(const QByteArray& data) const
{
	QByteArray json = QByteArray::fromBase64(
				data,
				QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
	QJsonDocument document = QJsonDocument::fromJson(json);
	return document.object();
}


QByteArray CJwtSessionControllerComp::InsertNewSession(const istd::IChangeable& object) const
{
	if (!m_sessionCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'SessionCollection' was not set", "CJwtSessionControllerComp");
		return QByteArray();
	}

	return m_sessionCollectionCompPtr->InsertNewObject("Session", "", "", &object);
}


QByteArray CJwtSessionControllerComp::CreateSignature(
			const QByteArray& headerBase64,
			const QByteArray& payloadBase64) const
{
	if (!m_secretKeyParamCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'SecretKeyParam' was not set", "CJwtSessionControllerComp");
		return QByteArray();
	}

	QString key = m_secretKeyParamCompPtr->GetName();
	if (key.isEmpty()){
		// No key (e.g. the secret store cannot be read): anybody could sign
		SendErrorMessage(0, "The JWT key is not available", "CJwtSessionControllerComp");

		return QByteArray();
	}

	return QMessageAuthenticationCode::hash(headerBase64 + '.' + payloadBase64, key.toUtf8(), QCryptographicHash::Sha256)
				.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}


QByteArray CJwtSessionControllerComp::GenerateJwt(const QByteArray& sessionId, const QByteArray& userId, const QByteArray& tenantId, const QByteArray& productId) const
{
	const qint64 issuedAt = QDateTime::currentSecsSinceEpoch();
	qint64 expiresAt = issuedAt + GetJwtLifetime();
	QJsonObject header;
	header["alg"] = "HS256";
	header["typ"] = "JWT";

	QJsonObject payload;
	payload["userId"] = QString(userId);
	payload["tenantId"] = QString(tenantId);
	payload["sessionId"] = QString(sessionId);
	payload["exp"] = expiresAt;
	// A client tells the lifetime from it, whatever its own clock says
	payload["iat"] = issuedAt;
	if (!productId.isEmpty()){
		payload[imtauth::s_jwtProductIdClaim] = QString::fromUtf8(productId);
	}

	QByteArray headerBase64 = JsonObjectToBase64(header);
	QByteArray payloadBase64 = JsonObjectToBase64(payload);
	QByteArray signature = CreateSignature(headerBase64, payloadBase64);
	if (signature.isEmpty()){
		SendErrorMessage(0, "Unable to generate JWT. Error: Signature is invalid", "CJwtSessionControllerComp");
		return QByteArray();
	}

	return headerBase64 + "." + payloadBase64 + "." + signature;
}


void CJwtSessionControllerComp::HandleRotatedTokenReuse(const QByteArray& refreshToken, const QByteArray& productId) const
{
	const auto found = m_rotatedTokens.constFind(GetTokenHash(refreshToken));
	if (found == m_rotatedTokens.cend()){
		return;
	}

	const RotatedToken rotated = *found;
	ISessionSharedPtr sessionInfoPtr = GetSession(rotated.sessionId);
	if (!sessionInfoPtr.IsValid() || sessionInfoPtr->GetProductId() != productId
				|| QDateTime::currentDateTimeUtc() >= sessionInfoPtr->GetExpirationDate()){
		return;
	}

	// Never issue credentials from a consumed refresh token. A retry or a second tab
	// can still hold the previous token, so leave a current successor intact.
	if (GetTokenHash(sessionInfoPtr->GetToken()) == rotated.successorHash){
		return;
	}
	const qint64 leewayMs = qint64(m_reuseLeewayAttrPtr.IsValid() ? *m_reuseLeewayAttrPtr : 30) * 1000;
	if (QDateTime::currentMSecsSinceEpoch() - rotated.rotatedAtMs <= leewayMs){
		// Clients of one session refreshing at once: the later one takes the stored token, nothing is closed
		return;
	}

	// Replaced, and its successor replaced too: somebody holds a copy of it. The session is closed for everybody holding it
	if (!RemoveSession(rotated.sessionId)){
		SendErrorMessage(0, QStringLiteral("Refresh token reuse: session removal failed; retaining rotation history"), "CJwtSessionControllerComp");
		return;
	}
	SendWarningMessage(0, QStringLiteral("Refresh token reuse: session removed"), "CJwtSessionControllerComp");
	ReportSessionEnded(*sessionInfoPtr, SessionEndReasons::s_refreshTokenReuse);
	for (auto iter = m_rotatedTokens.begin(); iter != m_rotatedTokens.end(); ){
		iter = (iter->sessionId == rotated.sessionId) ? m_rotatedTokens.erase(iter) : std::next(iter);
	}
	m_rotatedSessionEnds.remove(rotated.sessionId);
}


void CJwtSessionControllerComp::RememberRotatedToken(const QByteArray& refreshToken, const QByteArray& successorToken, const QByteArray& sessionId, qint64 sessionEndMs) const
{
	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	m_rotatedSessionEnds.insert(sessionId, sessionEndMs);

	if (nowMs >= m_nextPruneMs){
		// Often enough for short sessions, at most once a minute for long ones
		m_nextPruneMs = nowMs + qMin(qint64(60 * 1000), qint64(GetRefreshTokenLifetime()) * 500);
		for (auto iter = m_rotatedSessionEnds.begin(); iter != m_rotatedSessionEnds.end(); ){
			iter = (*iter <= nowMs) ? m_rotatedSessionEnds.erase(iter) : std::next(iter);
		}
		for (auto iter = m_rotatedTokens.begin(); iter != m_rotatedTokens.end(); ){
			iter = !m_rotatedSessionEnds.contains(iter->sessionId) ? m_rotatedTokens.erase(iter) : std::next(iter);
		}
	}

	RotatedToken rotated;
	rotated.sessionId = sessionId;
	rotated.successorHash = GetTokenHash(successorToken);
	rotated.rotatedAtMs = nowMs;
	m_rotatedTokens.insert(GetTokenHash(refreshToken), rotated);
}


QByteArray CJwtSessionControllerComp::GetTokenHash(const QByteArray& refreshToken)
{
	return QCryptographicHash::hash(refreshToken, QCryptographicHash::Sha256);
}


void CJwtSessionControllerComp::ReportSessionEnded(const ISession& session, const QString& reason) const
{
	// No actor: the server ends the session, not a user
	ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				SecurityAuditEvents::s_sessionEnded,
				ISecurityAuditLog::O_SUCCESS,
				QByteArray(),
				session.GetUserId(),
				reason,
				session.GetProductId(),
				ISecurityAuditLog::S_DEFAULT,
				session.GetTenantId());
}


QByteArray CJwtSessionControllerComp::GetSessionIdByRefreshToken(const QByteArray& refreshToken) const
{
	if (!m_sessionCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'SessionCollection' was not set", "CJwtSessionControllerComp");
		return QByteArray();
	}

	iprm::CParamsSet filterParams;

	iprm::CTextParam textParam;
	textParam.SetText(refreshToken);

	filterParams.SetEditableParameter("RefreshToken", &textParam);

	imtbase::ICollectionInfo::Ids elementIds = m_sessionCollectionCompPtr->GetElementIds(0, -1, &filterParams);

	if (!elementIds.isEmpty()){
		return elementIds[0];
	}

	return QByteArray();
}


int CJwtSessionControllerComp::GetJwtLifetime() const
{
	return GetLifetime(m_jwtLifetimeParamCompPtr.GetPtr(), m_jwtLifetimeAttrPtr.IsValid() ? *m_jwtLifetimeAttrPtr : 3600);
}


int CJwtSessionControllerComp::GetRefreshTokenLifetime() const
{
	return GetLifetime(m_refreshTokenLifetimeParamCompPtr.GetPtr(), m_refreshTokenLifetimeAttrPtr.IsValid() ? *m_refreshTokenLifetimeAttrPtr : 86400);
}


int CJwtSessionControllerComp::GetLifetime(const imeas::INumericValue* paramPtr, int attributeValue)
{
	if (paramPtr != nullptr){
		const imath::CVarVector values = paramPtr->GetValues();
		const int value = (values.GetElementsCount() > 0) ? qRound(values[0]) : 0;
		if (value >= 1){
			return value;
		}
	}

	return attributeValue;
}


} // namespace imtauth
