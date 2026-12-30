// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/ISerializable.h>

// ImtCore includes
#include <imtauth/IPersonalAccessToken.h>


namespace imtauth
{


/**
	Interface for managing personal access tokens.

	This interface provides operations for creating, validating, revoking, and
	managing personal access tokens (PATs) for API authentication. Tokens are
	securely generated and stored as SHA-256 hashes for security.

	Implements IChangeable to notify observers when tokens are created, revoked,
	or deleted.

	\ingroup Authorization
*/
class IPersonalAccessTokenManager: virtual public iser::ISerializable
{
public:
	enum ChangeFlags
	{
		CF_TOKEN_CHANGED = 0x638001
	};

	static constexpr const char* CN_TOKEN_ID = "TokenId";

	/**
		Result structure returned by CreateToken operation.
	*/
	struct TokenCreationResult
	{
		QByteArray tokenId;   ///< Unique identifier for the created token
		QByteArray rawToken;  ///< Plain text token value (returned only once at creation)
		bool success;         ///< True if token was created successfully
	};

	/**
		Result of DeleteActiveToken.
	*/
	enum DeletionResult
	{
		DR_DELETED,   ///< The token was active and is deleted
		DR_REVOKED,   ///< The token is revoked and was kept
		DR_NOT_FOUND, ///< The token does not exist
		DR_FAILED     ///< The token could not be checked or deleted
	};

	/**
		Create a new personal access token.

		Generates a cryptographically secure random token, hashes it with SHA-256,
		and stores it in the collection. The raw token value is returned only once
		and should be saved by the caller as it cannot be retrieved later.

		\param userId User ID who owns the token
		\param productId Product ID the token is scoped to (empty for no specific product)
		\param name Human-readable name for the token
		\param description Description of the token's purpose
		\param scopes List of permission scopes to grant to this token
		\param expiresAt Optional expiration timestamp (invalid QDateTime for no expiration)
		\param clientProductId Product whose server uses the token, empty for the token of a user
		\param tenantId Organization the token works in, empty for a token outside of any organization
		\return TokenCreationResult containing the token ID and raw token value
	*/
	virtual TokenCreationResult CreateToken(
		const QByteArray& userId,
		const QByteArray& productId,
		const QString& name,
		const QString& description,
		const QByteArrayList& scopes,
		const QDateTime& expiresAt,
			const QByteArray& clientProductId = QByteArray(),
			const QByteArray& tenantId = QByteArray()) = 0;

	/**
		Validate a personal access token.

		Checks if the provided token is valid by comparing its hash against stored
		hashes. Validates that the token is not revoked and not expired. Uses
		constant-time comparison to prevent timing attacks.

		\param rawToken Plain text token value to validate
		\param[out] userId User ID associated with the token (if valid)
		\param[out] tokenId Token ID associated with the token (if valid)
		\param[out] scopes Permission scopes granted to the token (if valid)
		\param[out] isCheckFailedPtr Optional: set when the token could not be checked, so false says nothing about the token
		\param[out] tenantIdPtr Optional: the organization the token works in, empty outside of any organization.
					A caller that cannot run the request in that organization must refuse the token rather than ignore it.
		\return True if token is valid, false if invalid, revoked, or expired
	*/
	virtual bool ValidateToken(
				const QByteArray& rawToken,
				QByteArray& userId,
				QByteArray& tokenId,
				QByteArrayList& scopes,
				QByteArray* productIdPtr = nullptr,
				QByteArray* clientProductIdPtr = nullptr,
				bool* isCheckFailedPtr = nullptr,
				QByteArray* tenantIdPtr = nullptr) const = 0;

	/**
		Get the tokens of the servers of a product.
		\param[out] isReadPtr Optional: false when the tokens could not be read, so an empty list is not "no tokens"
	*/
	virtual QByteArrayList GetServerTokenIds(const QByteArray& clientProductId, bool* isReadPtr = nullptr) const = 0;

	/**
		Get list of token IDs for a specific user.

		\param userId User ID to get tokens for
		\return List of token IDs owned by the user
	*/
	virtual QByteArrayList GetTokenIds(const QByteArray& userId) const = 0;

	/**
		Get token information by token ID.
		
		Returns a copy of the token object with all metadata except the raw token
		value (which is never stored or retrievable).

		\param tokenId Token ID to retrieve
		\return Shared pointer to token object, or nullptr if not found
	*/
	virtual IPersonalAccessTokenSharedPtr GetToken(const QByteArray& tokenId) const = 0;

	/**
		Revoke a personal access token.

		Marks the token as revoked, immediately invalidating it for authentication.
		The token remains in the collection for audit purposes but cannot be used.

		\param tokenId Token ID to revoke
		\return True if token was revoked successfully, false if token not found
	*/
	virtual bool RevokeToken(const QByteArray& tokenId) = 0;

	/**
		Change the permissions of a token; the next request with the token holds the new ones.
	*/
	virtual bool SetTokenScopes(const QByteArray& tokenId, const QByteArrayList& scopes) = 0;

	/**
		Update the last used timestamp for a token.

		Records when the token was last successfully used for authentication.
		This information can be used for monitoring and security auditing.

		\param tokenId Token ID to update
		\return True if timestamp was updated successfully, false if token not found
	*/
	virtual bool UpdateLastUsedAt(const QByteArray& tokenId) = 0;

	/**
		Delete a personal access token.

		Permanently removes the token from the collection. This operation cannot
		be undone. Consider using RevokeToken() instead for audit trail purposes.

		\param tokenId Token ID to delete
		\return True if token was deleted successfully, false if token not found
	*/
	virtual bool DeleteToken(const QByteArray& tokenId) = 0;

	/**
		Delete a token unless it is revoked.

		The check and the deletion are one step: a revocation running at the same time
		either keeps the token (DR_REVOKED) or finds it deleted.

		\param tokenId Token ID to delete
		\return The state of the token, see DeletionResult
	*/
	virtual DeletionResult DeleteActiveToken(const QByteArray& tokenId) = 0;
};


} // namespace imtauth

