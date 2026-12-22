# State shared between requests

A server does not handle all requests in one handler tree. State that must outlive a request lives in a component shared by the whole server, not in a request handler.

## Why handler state is lost

`imtrest::CWorkerManagerComp` keeps a pool of worker threads (`ThreadsLimit`; Puma sets 100). Every worker gets its own servlet, and the servlet is created by the `RequestHandler` / `Servlet` factory attribute of the server. A factory creates the whole handler tree again, so every worker owns its own instance of every controller below it. The WebSocket server also creates a tree per connection.

A request goes to the first idle worker. When all workers are busy, a new worker with a new tree is created. Two requests of one client are therefore often served by two different controller instances.

Any member of a controller that one request writes and a later request reads is wrong in this model:

- a map of pending confirmations;
- counters of failed attempts or issued codes;
- caches, locks and background threads that are meant to exist once.

It works with one worker and fails when requests meet different workers, which makes it an intermittent defect that depends on timing and load.

*Example:* `CUserControllerComp` kept the registrations that wait for their code in a member. `RegisterUser` stored one in the instance of worker A, `ConfirmRegistration` reached worker B, found nothing and answered "The code is wrong or expired".

## The rule

State shared between requests is kept in a component that the composition creates once at server level. The handler tree reaches it through a reference that is exported level by level (`ExportId`, `IsEnabled="false"` on every element between the server and the controller), like `AccountLockoutController` and the rate limiter of `CRateLimitedServletComp`.

Do not use a static or a process-wide singleton: the dependency would be hidden from the composition.

## Pending confirmations

`imtauth::IPendingConfirmationStore` is the shared store of the data that waits for a confirmation code:

| Method | Meaning |
|---|---|
| `Put(key, groupId, value, expiresAtMs)` | Stores the value. It replaces the entry of the same key and the entry of the same group, so one subject (for example one e-mail) has one pending entry. `expiresAtMs` 0 means no limit. |
| `Find(key, value)` | Gives the value. An expired entry is not found. |
| `Remove(key, expectedValue)` | Removes the entry. With an expected value it is removed only while it still holds that value. |
| `RemoveGroup(groupId)` | Removes the entry of the group. |

`imtauth::CPendingConfirmationStore` is the thread-safe in-memory implementation, `PendingConfirmationStore` of `ImtAuthPck` is its component.

`CUserControllerComp` (registrations) and `CProfileControllerComp` (new e-mails) take it through the optional reference `PendingConfirmationStore`. Without the reference they use a store of their own, and a confirmation then works only on the worker that took the request. Every server that confirms registrations or e-mails must set the reference.

### Wiring in a server

1. Add the `PendingConfirmationStore` element to the server composition, next to the other shared components.
2. Set the `PendingConfirmationStore` attribute of the handlers composition to it.
3. Export the attribute (`ExportId="PendingConfirmationStore"`, `IsEnabled="false"`) on every composition element between the handlers composition and `UserController` / `ProfileController`.

Puma does it in `PumaServerBase.acc`, `PumaHandlers.acc` and `RootDataController.acc`.

## Verification codes

`imtauth::CUserVerificationControllerComp` issues, checks and consumes the codes, and keeps the limits of an account: codes per window, wrong codes per window, a code that is spent after too many wrong tries. The codes are stored in the verification collection, but the limits and the lock that makes "check, count, remove" one step live in the controller itself.

A controller created in the handler tree is one per worker. The limits are then multiplied by the number of workers, and two workers can consume the same code at once. So one controller of the server does the work, and the controller of a tree only passes its calls to it:

- The server composition has the real controller: a `UserVerificationController` element with the verification collection and `CodeValidityPeriod`.
- The controller inside `UsersPage` / `ProfileController` has the optional reference `SharedController`. When it is set, every call goes to that controller. When it is not set, the controller works on its own, as before.
- The reference is exported like `PendingConfirmationStore`: `SharedUserVerificationController` for `UsersPage`, `SharedProfileVerificationController` for `ProfileController`. Puma has two shared controllers because the validity of an e-mail change code (600 s) differs from the one of the other codes (180 s).

A server that does not set the reference keeps the limits per worker. Every server that sends verification codes must set it.

## Known gaps

The `UserVerificationController` of other products (for example the in-memory verification collection of the IotPlatform `AdministrationPage`) is still created in the tree of each worker. It is to be wired like Puma when such a product starts to use the codes.
