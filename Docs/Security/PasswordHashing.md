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

`imtcrypt::IPasswordHasher::VerifyPassword` returns one of four results:

| Result | Meaning |
| --- | --- |
| `VR_MATCH` | The password matches. |
| `VR_MATCH_NEEDS_REHASH` | The password matches a value that should be replaced: an MD5 hash of the older format, a value with fewer iterations than configured, or a salt of another length. |
| `VR_MISMATCH` | The password does not match, or the stored value is empty or damaged. |
| `VR_UNVERIFIABLE` | The stored value cannot be checked here: an MD5 hash without the legacy generator, or a value in the PHC format of another algorithm. It is no match either. |

The comparison runs in constant time (`CRYPTO_memcmp`).
These values never match:
- a damaged value;
- a value with fewer than 1000 or more than 10 000 000 iterations;
- a hash that is not 32 bytes long;
- a password longer than 4096 bytes.

A failed verification costs the work of verifying a current hash, whatever the stored value is: empty, damaged,
unverifiable, an MD5 hash that does not match, or a salted hash with fewer iterations than configured, whose failed
verification is padded up to the configured count. The answer time therefore does not tell the stored format or
whether a user has a password at all. Only a password longer than 4096 bytes is refused at once.

## Sign-in and upgrade of old hashes

`imtauth::CCredentialControllerComp::CheckCredential` handles a sign-in:

1. It selects the user by the login (`Id`) only. The password hash is no longer a database filter.
2. It checks that exactly one user was found and that its login is the one asked for. A collection that ignores the filter therefore cannot let a sign-in through.
3. It verifies the password against the stored hash.
4. An unknown login still costs a verification, so the answer time does not reveal which logins exist. `CAuthorizationControllerComp` also runs the internal credential check for a login without a loadable user before it answers the failed attempt.
5. On `VR_MATCH_NEEDS_REHASH` it renews the hash through the optional `PasswordHashStore` reference (`imtauth::IPasswordHashStore`). The password history and the password change time stay as they are, and `CUserChangeGeneratorComp` does not record a password change. If the renewal fails, the old hash is kept and still works.

`IPasswordHashStore::ReplacePasswordHash` replaces exactly the verified hash by the new one in one atomic statement,
without saving the whole user and without a new revision. A concurrent change of the user is therefore not
overwritten. The replacement covers the current state and every retained revision of the user, including the password
histories, so no MD5 verifier of the same password stays behind in the database. `imtauthdb::CUserDatabaseDelegateComp`
implements it with an SQL `REPLACE` of the quoted JSON string value in the `Document` column of all rows of the user.
A cached user collection is invalidated after the renewal.

Without a `PasswordHashStore` the old hash is not renewed at sign-in.

A user saved from an older copy, for example from an editor opened before the renewal, must not write the replaced
hash back. `CUserDatabaseDelegateComp::CreateUpdateObjectQuery` therefore compares the saved user with the stored one
(`imtauth::KeepNewerStoredCredential`) before it writes the new revision:
- if the stored password change time is later, the copy did not take part in that change: the stored hash, history and
  change time are kept;
- if the change time is the same and the stored hash is stronger (PBKDF2 instead of MD5, or more iterations), the hash
  was renewed after the copy was loaded: the stored hash and history are kept.

A copy that sets a new password has a later change time, and a copy that renews the hash itself has the stronger hash,
so their changes are saved. The comparison reads the stored user right before the write; a renewal in the moment
between that read and the write is still lost and repeated at the next sign-in.

The SQL engines do not log bound values when a statement fails, only their names, because the renewal binds the
old and the new hash. Statements with literals, such as the save of a user with its hashes in the document, are
logged through `imtdb::RedactSqlForLog`, which leaves out long literals and literals that look like hashes.

So existing MD5 hashes are replaced at each user's next successful sign-in. No migration and no password reset is needed.
Users who never sign in keep their MD5 hash until an administrator sets a new password.

## Components

| Component | Location | Purpose |
| --- | --- | --- |
| `imtcrypt::IPasswordHasher` | `Include/imtcrypt/IPasswordHasher.h` | Interface: `HashPassword`, `VerifyPassword` |
| `imtcrypt::CPasswordHasher`, `imtcrypt::CPasswordHasherComp` | `Include/imtcrypt/` | PBKDF2 implementation; component `PasswordHasher` in `ImtCryptPck` |
| `imtauth::CreatePasswordHash`, `imtauth::VerifyPasswordHash` | `Include/imtauth/PasswordHashUtils.h` | Helpers used by every place that sets or checks a password |
| `imtauth::IPasswordHashStore` | `Include/imtauth/IPasswordHashStore.h` | Interface: atomic replacement of a hash in the current state and in all retained revisions of a user |
| `imtauthdb::CUserDatabaseDelegateComp` | `Include/imtauthdb/` | Implements `IPasswordHashStore` for the SQL user table (PostgreSQL, SQLite, DuckDB) |

Attributes of `PasswordHasher`:

| Attribute | Default | Description |
| --- | --- | --- |
| `Iterations` | 600000 | Iterations of new hashes. Values below 100 000 are raised to 100 000. Stored hashes with fewer iterations are renewed at the next sign-in. Raising the value does not weaken stored hashes. |
| `LegacyHashGenerator` | `HashCalculator` | MD5 generator used only to verify hashes of the older format. Without it those hashes are answered with `VR_UNVERIFIABLE` and never match. |
| `MaxParallelDerivations` | 0 | Highest number of key derivations running at the same time; further callers wait. 0 means half of the cores, at least one. |

These components have an optional `PasswordHasher` reference:
- `CredentialController`;
- `UserController`;
- `UserCollectionController`;
- `UserCollectionDocumentService`;
- `PasswordPolicy`.

Their `HashCalculator` reference is now optional too. Without a `PasswordHasher`, a component keeps the earlier behavior: it makes and compares MD5 hashes. A product that does not wire the hasher keeps working, but without the protection.

The composites `AuthorizationConcept`, `AuthorizationController`, `UserCollectionDocumentService` and `UsersPage` each
contain a hasher, export its attributes as `PasswordHashIterations` and `PasswordHashMaxParallelDerivations`, and export
the component itself as `PasswordHasher`. The `PasswordHasher` references inside them are exported as `PasswordHasher`
too, with their own hasher as the default. A product that uses several of these composites should pass one hasher to
all of them, for example `AuthorizationConcept/PasswordHasher`: then the iteration count is set in one place, and the
limit of parallel derivations holds for the whole server instead of once per composite.

`CredentialController` and `UserCollectionDocumentService` have an optional `PasswordHashStore` reference. The
composites export it under the same name as their user collection (`UserCollection` in `AuthorizationConcept` and
`AuthorizationController`, `UserRepository` in `UsersPage` and `UserCollectionDocumentService`), so a product wires
nothing extra. `UserSqlRepository` and `SQLiteUserRepository` export the interface `imtauth::IPasswordHashStore` of
their user database delegate, and the store is found in the user repository itself. A user collection without this
interface (a remote collection, a cache in front of the repository) leaves the reference empty; then old hashes are
verified but not renewed.

The user editor (`UserCollectionDocumentService`) refuses to set a password of an internal user when neither
`PasswordHasher` nor `HashCalculator` is wired, instead of skipping it. It renews the hash of an unchanged password only
through the store, which also replaces it in the retained revisions. If the store fails, the save is refused. Without a
store it does so only when the login changes, because a hash of the older format includes the login and would no longer
verify. A new hash of the older format, made for a renamed user without a `PasswordHasher`, is never written through
the store: it is saved together with the new login, so a cancelled or failed save keeps the old login working. After the store replaced a hash,
the editor replaces it in the current hash and in the password history of the edited user too, so the save does not
write it back.

## Password history

Two salted hashes of the same password differ, so `IPasswordPolicy::IsPasswordReused` cannot compare hashes.
Its signature changed:
- from `IsPasswordReused(userInfo, passwordHash)`;
- to `IsPasswordReused(userInfo, login, password)`.

The policy verifies the candidate against the current hash and against each remembered hash in the history. Hashes of the older format in an existing history still count.

`CheckNewPassword` no longer takes a hash. The new hash is made only after the policy accepts the password.

If neither `PasswordHasher` nor `HashCalculator` is wired into `PasswordPolicy` and the history is enabled, the reuse check refuses every password. It fails closed, so a misconfiguration cannot let a remembered password through.
The same holds for a single remembered hash that answers `VR_UNVERIFIABLE`, for example a salted hash with only a
`HashCalculator` wired. An empty current hash, as of a new user, is skipped.

Cost: each verification takes the time of one hash, about 0.2–0.5 s with the default count on a server core. With a history depth of 5, a password change verifies up to 6 hashes.

## Performance and limits

- A sign-in costs one PBKDF2 derivation. A renewal costs a second one.
- Every client can send sign-in attempts, also for unknown logins, and each costs a derivation of about 0.2–0.5 s of one
  core. The hasher therefore runs at most `MaxParallelDerivations` derivations at the same time; further requests wait
  on their worker thread. The other cores stay free for the rest of the server. Limiting the attempts per client
  address is the task of the reverse proxy in front of the server, which knows the real address.
- A sign-in of a user without an enabled system is refused after the work of a credential check, like a wrong
  password, so the answer time does not tell such accounts apart.
- Saving a user in the user editor verifies the password the editor sends, to tell an unchanged password from a new one. That costs one derivation per save.
- A password change for an unknown account or e-mail runs the credential check too, so it costs as much as one with a
  wrong old password and its answer time does not tell which accounts exist.
- Login throttling and lockout (`AccountLockoutController`) keep protecting against online guessing. The slow hash protects stored hashes that leak.

## Tests

- `Tests/SqlLogRedactionTest`: statements for the log keep short literals and lose documents and hashes.
- `Tests/PasswordHasherTest`: format, random salt, the RFC 7914 test vector, damaged values, values of another algorithm, renewal for fewer iterations, MD5 values with and without the legacy generator, the password length limit, iteration bounds, the limit of parallel derivations.
- `Tests/PasswordPolicyTest`: reuse among MD5 hashes, among salted hashes, and in a mixed history; the reuse check without hashing refuses, and so does a remembered hash that cannot be verified; a new user without a password is no reuse.
- `Tests/UserControllerTest`: an MD5 hash is renewed at sign-in through the store without a password change; without a store it is kept; unknown and empty credentials are refused; a password change stores a salted hash.
