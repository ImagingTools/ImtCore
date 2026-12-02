// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtCryptPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtCryptPck
{


I_EXPORT_PACKAGE(
			"ImtCryptPck",
			"Cryptography component package",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			Encryption,
			"Data encryption",
			"Cryptography Encrypt Decrypt");

I_EXPORT_COMPONENT(
			EncryptionBasePersistence,
			"Persistence based on encrypted data",
			"Persistence Encryption Decryption")

I_EXPORT_COMPONENT(
			StaticEncryptionKeyProvider,
			"Static provider of the encryption keys",
			"Keys AES RSA Encryption Decryption");

I_EXPORT_COMPONENT(
			HashCalculator,
			"MD5 Hash Calculator",
			"MD5 Hash Calculator");

I_EXPORT_COMPONENT(
			SecretKeyFile,
			"Key of the server for secrets at rest, kept in an owner-only file and created on first use",
			"Key Secret Encryption File AES");

I_EXPORT_COMPONENT(
			PasswordHasher,
			"Password hashing for storage: PBKDF2-HMAC-SHA256 with a random salt; verifies and renews MD5 hashes of the older format",
			"Password Hash PBKDF2 Salt Credential");

I_EXPORT_COMPONENT(
			SystemSecretProtector,
			"Protection of a secret at rest by the operating system",
			"Secret Protection DPAPI");

I_EXPORT_COMPONENT(
			PlatformMasterKeySource,
			"Master key protected by the operating system: Windows DPAPI, macOS Keychain, Linux systemd credential",
			"Secret Master Key DPAPI Keychain systemd");

I_EXPORT_COMPONENT(
			MasterKeyWrapper,
			"Encryption of data keys with the master key (AES-256-GCM)",
			"Secret Master Key Wrapping");

I_EXPORT_COMPONENT(
			FileSecretStore,
			"Store of named secrets in a file with envelope encryption",
			"Secret Store Password Envelope Encryption");

I_EXPORT_COMPONENT(
			SecretParam,
			"Text or name parameter whose value is a secret of the secret store",
			"Secret Store Password Parameter Text Name");


} // namespace ImtCryptPck


