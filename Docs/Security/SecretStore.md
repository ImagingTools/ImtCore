# Secret Store

Applications keep passwords of the database, the mail server or LDAP, API keys and similar secrets in a
secret store. Settings and configuration keep only the name of a secret (for example `smtp/password`).

This page describes phase 1: the store, envelope encryption and the master key of the operating system on
Windows, macOS and Linux. Later phases are listed at the end.

## Design

```
secret ──AES-256-GCM──► value          (own random data key per secret; name and version authenticated)
data key ──AES-256-GCM──► wrapped key  (master key; name of the secret authenticated)
master key ── kept by the operating system: DPAPI · Keychain · systemd credential (TPM2) · key file
```

- **Envelope encryption.** Each secret has its own random 256-bit data key. The data key is wrapped with the
  master key (`IKeyWrapper`). The master key never leaves the key wrapper and is never written by the store.
- **Authenticated encryption.** AES-256-GCM with a random 96-bit nonce. The name of the secret is bound to the
  wrapped key, name and version to the value: an entry copied to another name, a changed version or one changed
  byte does not decrypt.
- **Master key ID.** Every entry carries the ID of the master key it was made with (8 bytes of
  HMAC-SHA256(key, "imtcore-key-id"), reveals nothing about the key). Another master key is reported as such.
- **Fail closed.**
  - A store file that cannot be read, is damaged or has an unknown version is reported (`RR_UNAVAILABLE`)
    and never overwritten.
  - A master key that cannot be read (locked Keychain, foreign DPAPI account, damaged key file) is an error;
    no new key is created then.
  - A new master key is created only for an empty store. A missing key with stored entries, or entries of
    another master key, stop every write: a second key would hide the loss of the first.
- **No secrets in logs.** Logs name secrets but never contain values or keys. Keys in memory are wiped
  (`OPENSSL_cleanse`) when no longer needed.
- Only OpenSSL (already a dependency) and the APIs of the operating systems are used.

## Master key per platform (`PlatformMasterKeySource`)

| Platform | Where the master key is | Created by |
| --- | --- | --- |
| Windows | Key file (`KeyFilePath`/`KeyFileParam`) encrypted with DPAPI, bound to the account of the process (`MachineScope` = false) or to the machine | application, on the first stored secret |
| macOS, iOS | Keychain, generic password: service `KeychainService` (ImtCore), account `KeyName` (imtcore-master-key), "this device only" | application, on the first stored secret |
| Linux with systemd | systemd credential `KeyName` in `$CREDENTIALS_DIRECTORY`, decrypted by systemd for the service, bound to the TPM2 if there is one | administrator, with `systemd-creds` |
| Linux without the credential | Key file readable by the owner only; off with `AllowPlainKeyFile` = false | application, on the first stored secret |

### Windows

- Run the service under its own account. With `MachineScope` = false only that account can decrypt the key file.
- The key file cannot be decrypted on another machine or by another account: restoring a backup on new hardware
  needs the recovery export of phase 2.

### macOS

- A launchd daemon running as root uses the System keychain; a user agent uses the login keychain of the user.
- A locked keychain or a denied access is reported and not taken for a missing key.

### Linux

Create the credential once (as root), then let systemd hand it to the service:

```sh
keyFile=$(mktemp -p /run imtcore-master-key.XXXXXX)  # created with mode 0600
trap 'shred -u "$keyFile" 2>/dev/null' EXIT
head -c 32 /dev/urandom > "$keyFile"
systemd-creds encrypt --name=imtcore-master-key "$keyFile" /etc/credstore.encrypted/imtcore-master-key
```

In the unit of the service:

```ini
[Service]
LoadCredentialEncrypted=imtcore-master-key:/etc/credstore.encrypted/imtcore-master-key
```

`systemd-creds` uses the TPM2 of the machine and the host key (`--with-key=auto`). The decrypted credential is
visible to this service only, in memory (`$CREDENTIALS_DIRECTORY`). Set `AllowPlainKeyFile` = false to refuse
running without it.

Back up `/etc/credstore.encrypted/imtcore-master-key` with the store; a TPM-bound credential decrypts on the
same machine only.

## Store file (`FileSecretStore`)

- One JSON file (`FilePath`/`FileNameParam`), written atomically, readable and writable by the owner only.
- Several processes may share the file: writes take a lock file (`<file>.lock`) and read the file again first.
- The file is limited to 16 MiB: a write that would make it larger is refused and the file is left unchanged.
- Format:

```json
{
    "format": "ImtCoreSecretStore",
    "version": 1,
    "secrets": {
        "smtp/password": {
            "version": 3,
            "keyId": "9f2c4e1a7b3d5e60",
            "wrappedKey": "<base64>",
            "value": "<base64>",
            "updated": "2026-12-01T13:45:00Z"
        }
    }
}
```

- Names: 1 to 128 characters, letters, digits and `. _ - /`.
- `SetSecret` stores or replaces a secret. `AddSecret` stores it only if the store holds none of this name, under the
  lock of the file, so of several processes creating the same key only the first one keeps it and all read that one.
- Back up the store file together with the master key. Neither is of use without the other.

## Wiring

```
FileSecretStore (ISecretStore)
  └─ KeyWrapper:      MasterKeyWrapper (IKeyWrapper)
                        └─ MasterKeySource: PlatformMasterKeySource (IMasterKeySource)
```

All three are in `ImtCryptPck`. Platform libraries: `crypt32` on Windows, the `Security` and `CoreFoundation`
frameworks on macOS and iOS (linked by `imtcrypt`).

## Using the store in a server

`ImtCoreVoce/SecretStore` is the store as one composite (exports `StoreFileParam`, `MasterKeyFileParam`,
`MasterKeyName`, `KeychainService`, `MachineScope`, `AllowPlainKeyFile`, `Log`; interfaces `imtcrypt::ISecretStore`
and `imtcrypt::ISecretStoreMaintenance`).

Secrets reach their users through `ImtCryptPck/SecretParam`, a text and name parameter backed by one secret.
It takes the place of the parameter that held the value in plain text; the reading component does not change.

| Secret | Name | Where | What a product does |
| --- | --- | --- | --- |
| SMTP password | `smtp/password` | `ImtHttpServerVoce/SmtpServerParams`: `PasswordParam` is a `SecretParam` | set the exported `SecretStore` |
| JWT key | `jwt/key` | `ImtAuthVoce/JwtSessionController`: `SecretKey` (`Name` tag, 32 random bytes, no migration) replaces the UUID | set the exported `SecretStore` |
| Database password | `database/password` | `DatabaseAccessSettings.PasswordParam`, exported as `DatabasePasswordParam` from `ServerSettings`, `PreferencesDatabase`, `ServerPageDataModel` | add a `SecretParam` and set the export |
| OIDC client secret | `oidc/<provider>/client-secret` | `ClientSecretParam` of the provider | add a `SecretParam` |
| Key of the second factors | `mfa/key` | `ImtAuthVoce/MfaManager`: `SecretStore` (32 random bytes, created at the first enrollment with `AddSecret`) | set the exported `SecretStore` |

Without `SecretStore` a `SecretParam` is an ordinary parameter (value in memory and in the settings file), so the
SMTP and JWT composites behave as before until a product connects the store; an existing `key.xml` stays the key.

Behaviour of `SecretParam`:

- Reading gives the secret, kept in memory for `CacheSeconds` (60). A store that cannot be read gives the last
  value read, or an empty text; never a default. Store errors are logged at most once per `CacheSeconds`.
- Setting the value (settings page) writes it to the store; an empty value removes the secret.
- In settings files it is an empty text under the tag of the parameter it replaces (`ArchiveTagId`: `Text` for
  text parameters, `Name` for name parameters such as the UUID). A value found in an old settings file is moved to
  the store (`MigrateLegacyValue`); the file holds it until it is saved again.
- `GeneratedLength` > 0 creates a random secret of that many bytes when there is none (keys, never passwords).
  The JWT key is generated new instead of taken from `key.xml`, which held it in plain text: all sessions end once
  at the switch. Delete `key.xml` afterwards.

`DatabaseAccessSettings` with `PasswordParam`:

- The password of the composition (`Password` attribute) goes to the parameter once if it holds none; remove it
  from the composition afterwards and set the real password with `SecretStoreTool set database/password`.
- A password in an old settings file or in a copy from the settings page goes to the parameter; settings files
  hold none. If the store refuses it, it stays in the settings and is used, so the database stays reachable.

`JwtSessionController` refuses to sign or accept tokens while its key is empty, e.g. when the store cannot be read
at the start; before, an empty key would have made tokens with an empty signature valid.

## `SystemSecretProtector` on Linux and macOS

`ImtCryptPck/SystemSecretProtector` (`imtcrypt::CSystemSecretProtectorComp`) protects with DPAPI on Windows.
On Linux and macOS it used to return the secret unchanged, so the secret was stored in clear text. Now
`Protect` and `Unprotect` fail there. Windows is unchanged.

Effect on a server on Linux or macOS that uses it: a component that stores secrets through it can no longer
store a new secret, and can no longer read one it stored before (in clear text).

Check a product: search its compositions (`*.acc`, `*.accl`) and code for `SystemSecretProtector`. If it is
used only on Windows, nothing changes.

Migration:

1. Replace it by `ImtCryptPck/AesGcmSecretProtector` and set `SecretStore` to the store of the server: the key is
   then created with the first secret (`StoredKeyName`, default `protector/key`) and nothing has to be configured.
   Without a store, or to keep an existing key, set the key yourself; it has precedence. It is 32 bytes, Base64, in the environment variable
   named by `KeyEnvironmentVariable` (default `IMT_SECRET_KEY`), e.g. `openssl rand -base64 32`. Keep the key
   outside the data it protects and back it up: without it the secrets cannot be read.
2. Set every secret again after the update (e.g. on the settings page). Values stored before are clear text and
   are refused by `AesGcmSecretProtector` as well; note them before the update if they are not known elsewhere.

Secrets of servers (database, SMTP, JWT, OIDC) belong in the secret store (`SecretParam`, above) instead.

## Existing code this replaces later

| Today | Problem |
| --- | --- |
| `imtbase::CPasswordObfuscator` (database password in the settings) | Obfuscation, not encryption; not used with `PasswordParam` |
| `CAesEncryption` with `StaticEncryptionKeyProvider` (licenses) | AES-CBC without authentication, fixed key and IV in the configuration |
| SMTP password, OIDC client secrets, JWT key (`key.xml`) | Plain text in configuration and settings files; `SecretParam` replaces them |

## Master key outside the machine: key wrappers

`FileSecretStore` takes any `IKeyWrapper`. Besides `MasterKeyWrapper` (master key of the operating system) there are
wrappers whose key never leaves a device or service:

| Wrapper | Package | Key | Context binding | Recovery file | Rotation |
| --- | --- | --- | --- | --- | --- |
| `MasterKeyWrapper` | `ImtCryptPck` | 32 bytes from `PlatformMasterKeySource` (DPAPI, Keychain, systemd credential, key file) | AES-GCM AAD | yes | new key, old one replaced |
| `Pkcs11KeyWrapper` | `ImtCryptPck` | AES-256 in an HSM, smart card or TPM (tpm2-pkcs11), sensitive and not extractable | AES-GCM AAD in the token | no: back up the token | new key; the old one is kept as `<KeyLabel>.retired.<ID>` |
| `TpmKeyWrapper` | `ImtCryptPck` | RSA-2048 in the TPM of a Windows machine (Platform Crypto Provider) | hash of the context inside the RSA-OAEP data | no: the key dies with the machine | no |
| `VaultTransitKeyWrapper` | `ImtComPck` | derived `aes256-gcm96` transit key in HashiCorp Vault or OpenBao | Vault key derivation context | no: back up Vault | Vault adds a key version; old versions still decrypt |

### PKCS#11

- `ModulePath`, `TokenLabel`, `KeyLabel` (`imtcore-master-key`), `PinFilePath` (one line; `$CREDENTIALS_DIRECTORY`
  in the path is replaced, so a systemd credential can hold the PIN).
- The key is created on the first secret: `CKM_AES_KEY_GEN`, `CKA_TOKEN`, `CKA_PRIVATE`, `CKA_SENSITIVE`,
  not `CKA_EXTRACTABLE`, a random `CKA_ID`. Two keys with the same label are an error.
- A wrong PIN or a missing token is an error, never a missing key.
- A rotation stopped between the two label changes leaves only `<KeyLabel>.pending`; the next session makes it the
  current key, and the journal of the store finishes the rotation. A pending key is never destroyed while there is no
  current key, and a lost session (token removed, network HSM gone) is closed at once and opened again on the next call.
- The IV of AES-GCM is chosen by the wrapper. HSMs in a strict FIPS mode that only accept IVs generated in the token
  refuse this; such a token is not supported yet.
- Tested with SoftHSM 2. Linux TPM: `tpm2-pkcs11`.

### Windows TPM

- `KeyName`, `MachineKey`. Windows only; elsewhere the key is reported as not available.
- Tested on Windows 11 with a TPM 2.0 (Intel PTT): RSA-OAEP with SHA-256, context binding, a store with the key.
  `SecretStoreTest` creates a key of its own in the TPM of the machine and deletes it; without a TPM it skips.
- Use it where the secrets can be set again after a hardware loss, or keep them elsewhere.
- Wrapping uses the public half of the RSA key, so anyone who can read the public key and write the store file can put
  in a data key of their own and secrets they chose. Only unwrapping needs the TPM. The other wrappers do not allow
  this; protect the store file accordingly.

### Vault / OpenBao

- `Address`, `Namespace`, `Mount` (`transit`), `KeyName`, and either `TokenFilePath` (e.g. the sink of Vault Agent)
  or AppRole (`AppRoleMount`, `RoleIdFilePath`, `SecretIdFilePath`).
- A 403 is checked with `auth/token/lookup-self`: a refused token (expired, revoked) leads to one new login and one more
  try; a right missing in the policy is reported as it is and costs no login, so it never uses up an AppRole secret ID
  with a limited number of uses.
- The key is read (`GET transit/keys/<KeyName>`) once and again after any request Vault refuses, not before every use:
  a read of a secret is one `decrypt`.
- TLS is always verified; `CaCertificatePath` adds the CA of the Vault server.
- Requests run in a network thread of their own. The calling thread waits without running its events, so nothing
  enters the secret store again while it holds its lock.
- The key must be derived (`derived=true`); a key without derivation is refused, because it would not bind the context.
- Policy for the application: `create`/`read` on `transit/keys/<KeyName>`, `update` on `transit/encrypt/<KeyName>`,
  `transit/decrypt/<KeyName>` and `transit/keys/<KeyName>/rotate`.

A store shared by several servers (a cluster) needs a key all of them reach: PKCS#11 network HSM or Vault; or the same
local master key restored on each machine from one recovery file.

## Recovery of the master key

A master key kept by DPAPI, a TPM-bound systemd credential or the Keychain cannot be moved to another machine.
Without a copy, a lost machine means lost secrets. A **recovery file** is that copy:

- The master key encrypted with AES-256-GCM under a key derived from a passphrase with scrypt
  (N = 2^17, r = 8, p = 1: 128 MiB and about a second per try, which makes guessing slow).
- The passphrase has at least 12 characters. The file holds the ID of the key; an import checks it.
- An import is refused while a master key exists, and for a key other than the one the stored secrets were made
  with. Nothing is overwritten.
- Keep the file offline (safe, password manager of the operations team) and the passphrase apart from it.

`ISecretStoreMaintenance::ExportRecovery` / `ImportRecovery`; `CMasterKeyRecovery` holds the format.

## Rotation of the master key

`ISecretStoreMaintenance::RotateMasterKey` replaces the master key and wraps every data key again; the encrypted
values and their versions stay as they are. Order of the steps, so that a crash never loses a secret:

1. All data keys are unwrapped with the current key and wrapped with a new one, in memory. One failure stops all.
2. The result is written to a journal, `<store>.rotating`.
3. The new key replaces the old one where it is kept (`IMasterKeySource::ReplaceMasterKey`, one atomic step:
   a renamed file, one Keychain item update). After a failure the key that is current now decides: the old one
   removes the journal (old key, old store); the new one goes on with step 4; neither (a token went away in the
   middle of its commit) leaves the journal for the next use of the store.
4. The store file is replaced by the journal content, the journal is removed.

The next use of the store finishes a rotation interrupted between 3 and 4 (the journal fits the current key) or
drops a journal of a key that was never kept. A damaged journal is left alone and reported.

A systemd credential is replaced by the administrator, not by the application; on Linux with a credential the
rotation is refused. Recovery files of the old key are of no use after a rotation: export a new one.

## Command line tool (`SecretStoreTool`)

Run it as the account of the service, with the store and key file of the service, so it uses the same master key.

```sh
SecretStoreTool --store <store file> [--key-file <key file>] <command> [argument]

status                  # state of the store and its master key; exit code 2 on a problem
list                    # names of the secrets
set <name>              # value from standard input (no echo on a terminal)
remove <name>
export-recovery <file>  # passphrase from standard input, twice on a terminal
import-recovery <file>
rotate
```

The tool never prints a secret. On Linux with a systemd credential run it inside the credential of the service:

```sh
systemd-run --pipe --wait -p User=<service user> \
    -p LoadCredentialEncrypted=imtcore-master-key:/etc/credstore.encrypted/imtcore-master-key \
    SecretStoreTool --store <store file> status
```

The tool uses the default names of `PlatformMasterKeySource` (key `imtcore-master-key`, Keychain service `ImtCore`,
DPAPI of the account).

## Not covered yet

- The rollback of a whole store file (an older backup) is not detected.
- The DPAPI and Keychain code paths have no automatic tests; they were written against the documented APIs and
  must be checked on Windows and macOS (TeamCity build, then a manual store/read round trip).

## Phases

1. Done: `ISecretStore`, envelope encryption, file store, master key of Windows, macOS and Linux.
2. Done: recovery file, rotation, `SecretStoreTool`, and store-backed parameters for database and SMTP passwords,
   JWT keys and OIDC client secrets; the key of the second factor (MFA). Next: product wiring, LDAP passwords.
3. Done: master key in an HSM or TPM on Linux (PKCS#11), a Windows TPM (CNG Platform Crypto Provider) or
   Vault/OpenBao Transit as further `IKeyWrapper`s. Open: a store in the database for clusters.
