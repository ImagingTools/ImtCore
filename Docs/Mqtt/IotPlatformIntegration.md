# IotPlatform integration: required transaction boundary

This is an implementation handoff, not an installed IotPlatform sink. Inspection
of the current `ImagingTools/IotPlatform` main branch found
`Include/iotrest/CDevicePackageServletCompBase.h/.cpp`, but not
`Include/iotrest/IDevicePackageProcessor.h`,
`Include/iotmqtt/CMqttDevicePackageSinkComp.h` or `Documentation/Mqtt/AgentCards.md`.
The existing `ProcessPackage` calls `StorePackage`, then creates and archives the
response. `StorePackage` returns void; session values, logs and readings are
written independently, and failures are logged while a device response is still
returned. Reusing the HTTP path as an idempotent MQTT sink would falsely report
success for partially stored business data.

## Required work in IotPlatform

1. Extract the package processing contract with an explicit result distinguishing
   unknown/malformed packages, transient database failures and committed success.
   Preserve existing HTTP semantics through a compatibility adapter. Require the
   MQTT path to validate device identity against authenticated client/topic data.
2. Add a transaction-aware write service for readings, session values, logs,
   receipt/event ID and response outbox on the *same* DB connection/transaction.
   Do not insert the receipt separately from business effects. A unique event
   ID must identify a committed effect, and mismatched payloads must be rejected.
3. Implement `IMqttIdempotentMessageSink` using that service, advertise capability
   only when all routes obey the contract, and send responses from a committed
   outbox. Define response QoS and device command/deduplication behavior explicitly.
4. Wire the ACF composition and enforce real per-device authentication/topic
   authorization. Device authentication and topic scheme remain owner decisions
   in the original ImtCore design; do not silently select a production policy.
5. Run process-kill tests after each business write, before and after the shared
   commit, with retransmissions and duplicate receipt checks. Preserve HTTP
   protocol regressions for existing device servlets.

The current ImtCore code provides an idempotent sink interface and a disposable
PostgreSQL example in CrashCheck; the example is not a production device writer.
No IotPlatform files were changed, and no claims of end-to-end exactly-once are
made until the above application contract is implemented and tested.
