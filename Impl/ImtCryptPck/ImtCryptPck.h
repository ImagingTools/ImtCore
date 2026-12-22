// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TModelCompWrap.h>

// ImtCore includes
#include <imtcrypt/IHashGenerator.h>
#include <imtcrypt/CMD5HashCalculator.h>
#include <imtcrypt/CPasswordHasherComp.h>
#include <imtcrypt/CEncryption.h>
#include <imtcrypt/CEncryptionBasedPersistenceComp.h>
#include <imtcrypt/CStaticEncryptionKeyProviderComp.h>
#include <imtcrypt/CSystemSecretProtectorComp.h>
#include <imtcrypt/CProtectedTextParamComp.h>
#include <imtcrypt/CAesGcmSecretProtectorComp.h>
#include <imtcrypt/CPlatformMasterKeySourceComp.h>
#include <imtcrypt/CMasterKeyWrapperComp.h>
#include <imtcrypt/CFileSecretStoreComp.h>
#include <imtcrypt/CSecretParamComp.h>
#include <imtcrypt/CPkcs11KeyWrapperComp.h>
#include <imtcrypt/CTpmKeyWrapperComp.h>


namespace ImtCryptPck
{


typedef icomp::TMakeComponentWrap<
			imtcrypt::CEncryption,
			imtcrypt::IEncryption> Encryption;
typedef imtcrypt::CEncryptionBasedPersistenceComp EncryptionBasePersistence;
typedef icomp::TModelCompWrap<imtcrypt::CStaticEncryptionKeyProviderComp> StaticEncryptionKeyProvider;
typedef icomp::TMakeComponentWrap<imtcrypt::CMD5HashCalculator, imtcrypt::IHashGenerator> HashCalculator;
typedef imtcrypt::CPasswordHasherComp PasswordHasher;
typedef imtcrypt::CSystemSecretProtectorComp SystemSecretProtector;
typedef icomp::TModelCompWrap<imtcrypt::CProtectedTextParamComp> ProtectedTextParam;
typedef imtcrypt::CAesGcmSecretProtectorComp AesGcmSecretProtector;
typedef imtcrypt::CPlatformMasterKeySourceComp PlatformMasterKeySource;
typedef imtcrypt::CMasterKeyWrapperComp MasterKeyWrapper;
typedef imtcrypt::CFileSecretStoreComp FileSecretStore;
typedef icomp::TModelCompWrap<imtcrypt::CSecretParamComp> SecretParam;
typedef imtcrypt::CPkcs11KeyWrapperComp Pkcs11KeyWrapper;
typedef imtcrypt::CTpmKeyWrapperComp TpmKeyWrapper;


} // namespace ImtCryptPck
