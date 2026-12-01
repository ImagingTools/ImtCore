# Password Hashing

Passwords of users of the user collection are stored as salted hashes made with a slow key derivation.
This replaces the earlier MD5 hash of login and password, which had no salt and could be computed billions of
times per second.

## Format

New hashes use PBKDF2-HMAC-SHA256 from the bundled OpenSSL. The stored value is a PHC string:

```
$pbkdf2-sha256$i=600000$<salt>$<hash>
```

| Part | Value |
| --- | --- |
| `i` | Iteration count. The default is 600 000, the OWASP 2023 recommendation for PBKDF2-HMAC-SHA256. |
| salt | 16 random bytes from `RAND_bytes`, standard Base64 without padding. Each password gets its own salt. |
| hash | 32-byte derived key, standard Base64 without padding. |

The value names its algorithm and parameters, so it can be verified after the configured iteration count changes.
The login is not part of the hash, so renaming a user keeps the password.

Argon2id is not used because it needs OpenSSL 3.2 or later on every build platform.
The format leaves room to add it later as another algorithm name.

## Verification

`imtcrypt::IPasswordHasher::VerifyPassword` returns one of three results:

| Result | Meaning |
| --- | --- |
| `VR_MATCH` | The password matches. |
| `VR_MATCH_NEEDS_REHASH` | The password matches a value that should be replaced: an MD5 hash of the older format, a value with fewer iterations than configured, or a salt of another length. |
| `VR_MISMATCH` | The password does not match, or the stored value is unknown or damaged. |

The comparison runs in constant time (`CRYPTO_memcmp`).
These values never match:
- a damaged value;
- a value with fewer than 1000 or more than 10 000 000 iterations;
- a hash that is not 32 bytes long;
- a password longer than 4096 bytes.

## Sign-in and upgrade of old hashes

`imtauth::CCredentialControllerComp::CheckCredential` handles a sign-in:

1. It selects the user by the login (`Id`) only. The password hash is no longer a database filter.
2. It checks that exactly one user was found and that its login is the one asked for. A collection that ignores the filter therefore cannot let a sign-in through.
3. It verifies the password against the stored hash.
4. An unknown login is verified against a dummy hash, so the answer time does not reveal which logins exist.
5. On `VR_MATCH_NEEDS_REHASH` it stores a new hash of the same password. The password history and the password change time stay as they are, and `CUserChangeGeneratorComp` does not record a password change. If the store fails, the old hash is kept and still works.

So existing MD5 hashes are replaced at each user's next successful sign-in. No migration and no password reset is needed.
Users who never sign in keep their MD5 hash until an administrator sets a new password.

## Components

| Component | Location | Purpose |
| --- | --- | --- |
| `imtcrypt::IPasswordHasher` | `Include/imtcrypt/IPasswordHasher.h` | Interface: `HashPassword`, `VerifyPassword` |
| `imtcrypt::CPasswordHasher`, `imtcrypt::CPasswordHasherComp` | `Include/imtcrypt/` | PBKDF2 implementation; component `PasswordHasher` in `ImtCryptPck` |
| `imtauth::CreatePasswordHash`, `imtauth::VerifyPasswordHash` | `Include/imtauth/PasswordHashUtils.h` | Helpers used by every place that sets or checks a password |

Attributes of `PasswordHasher`:

| Attribute | Default | Description |
| --- | --- | --- |
| `Iterations` | 600000 | Iterations of new hashes. Values below 100 000 are raised to 100 000. Stored hashes with fewer iterations are renewed at the next sign-in. Raising the value does not weaken stored hashes. |
| `LegacyHashGenerator` | `HashCalculator` | MD5 generator used only to verify hashes of the older format. Without it those hashes never match. |

These components have an optional `PasswordHasher` reference:
- `CredentialController`;
- `UserController`;
- `UserCollectionController`;
- `UserCollectionDocumentService`;
- `PasswordPolicy`.

Their `HashCalculator` reference is now optional too. Without a `PasswordHasher`, a component keeps the earlier behavior: it makes and compares MD5 hashes. A product that does not wire the hasher keeps working, but without the protection.

The composites `AuthorizationConcept`, `AuthorizationController`, `UserCollectionDocumentService` and `UsersPage` wire the hasher. They export its iteration count as `PasswordHashIterations`.

## Password history

Two salted hashes of the same password differ, so `IPasswordPolicy::IsPasswordReused` cannot compare hashes.
Its signature changed:
- from `IsPasswordReused(userInfo, passwordHash)`;
- to `IsPasswordReused(userInfo, login, password)`.

The policy verifies the candidate against the current hash and against each remembered hash in the history. Hashes of the older format in an existing history still count.

`CheckNewPassword` no longer takes a hash. The new hash is made only after the policy accepts the password.

If neither `PasswordHasher` nor `HashCalculator` is wired into `PasswordPolicy` and the history is enabled, the reuse check refuses every password. It fails closed, so a misconfiguration cannot let a remembered password through.

Cost: each verification takes the time of one hash, about 0.2–0.5 s with the default count on a server core. With a history depth of 5, a password change verifies up to 6 hashes.

## Performance and limits

- A sign-in costs one PBKDF2 derivation. A renewal costs a second one.
- Saving a user in the user editor verifies the password the editor sends, to tell an unchanged password from a new one. That costs one derivation per save.
- Login throttling and lockout (`AccountLockoutController`) keep protecting against online guessing. The slow hash protects stored hashes that leak.

## Tests

- `Tests/PasswordHasherTest`: format, random salt, the RFC 7914 test vector, damaged values, renewal for fewer iterations, MD5 values with and without the legacy generator, the password length limit, iteration bounds.
- `Tests/PasswordPolicyTest`: reuse among MD5 hashes, among salted hashes, and in a mixed history; the reuse check without hashing refuses.
- `Tests/UserControllerTest`: an MD5 hash is renewed at sign-in without a password change; unknown and empty credentials are refused; a password change stores a salted hash.
