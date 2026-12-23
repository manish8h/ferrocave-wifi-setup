# V3.8 bench acceptance and power-loss plan

Run on expendable, labeled ESP32 boards with synthetic credentials and two isolated 2.4 GHz access points. Keep a known-good baseline and a copy of each device certificate. Use a current-limited supply with a programmable low-voltage power switch, a common ground and an isolated serial logger. Disconnect USB power and prevent backfeeding through UART, GPIO or other peripherals. Confirm the board rail actually drops, using a scope. Do not switch mains wiring. A reset-button press alone does not simulate flash power loss.

## Automated preflight

Run `sh tools/test.sh`. The host harness compiles the actual configuration service, migration, guard and store with an in-memory NVS substitute. It interrupts after simulated mutations and commits, then boots twice. It also checks failed writes, stale slots, missing guards, damaged journals, partial legacy state, generation exhaustion and a failed radio reset. It does not emulate page reclamation, physical torn writes, SDK timing or network requests.

## Physical procedure

1. Before each case record board ID, build, supply voltage, NVS usage, active slot, generation, network and expected login. Keep passwords and private keys out of evidence. Establish a no-cut control first.
2. Trigger the operation. Vary cut timing across the entire operation, including before acknowledgement, during flash activity and after success. Use a spare GPIO with temporary bench-only pulses around journal, slot, floor and reset operations if precise timing is needed. Start with at least 20 randomized cuts per operation and repeat near full NVS. Hold power off until rails discharge, then restore stable power with BOOT released.
3. Boot twice without issuing another write. Record serial diagnostics, selected generation, AP state, login results in fresh browser sessions, network and certificate fingerprint. Repeat a cut during recovery itself. Restore the test baseline between independent trials.
4. Stop qualification on any credential rollback, mixed record, unexplained erase, automatic provisioning from corrupt storage, restart loop, identity change or plaintext credential endpoint. Save the failing timings and logs.

| Cut or fault | Required outcome |
|---|---|
| V3.7 adoption and complete legacy import | Same credentials and hostname, one accepted generation, no repeated import. A partial or unknown source stays offline. |
| Blank setup before and after DHCP | No committed partial record. Before a durable journal, setup remains available. After it, the complete new record can replay. |
| Administrator update and replay | Old credentials may remain only before the durable journal. After verified success the old password always fails. Delete or corrupt the latest slot separately and require lockout. |
| Wi-Fi change and hostname change | Try wrong key, unavailable AP, no DHCP, same SSID with changed key and valid second AP. Failed trials preserve storage. Successful changes survive both boots. |
| Reset before and after marker, during each erase and final marker clear | Before the marker the old complete configuration may survive. Once marked, no old login or connection is allowed. Recovery ends in blank setup with unchanged setup identity. |
| Storage exhaustion and damaged metadata | Fail closed on ambiguous data. Check that the default NVS partition was not automatically formatted. A pending reset may require service if writes cannot complete. |

## Portal and TLS regression checks

- Run at least 25 setup open/close cycles. Confirm timeout countdown, stale-token rejection, scan cooldown, AP-only setup access, rate limits, mDNS recovery and manual/initial/recovery behavior. Restore saved Wi-Fi while a trial is running. Verify only the intended credentials can commit.
- Verify the known public certificate using the guide. Reject an unrelated certificate and the wrong hostname. Check that HTTP port 80 cannot accept credentials, wrong passwords trigger lockout, and a missing action token cannot mutate state. Verify dashboard login and all actions from two browsers, including after password rotation.
- Record free heap, minimum free heap, largest allocatable block and task stack high-water marks at idle, during handshake, full scans and repeated page loads. Check for watchdog resets, leaks and starvation under concurrent clients. Validate the single-connection limit and behavior after abruptly disconnecting a client.
- Confirm release serial logs never disclose passwords. Test on the exact hardware and flash layout intended for deployment before approving a rollout.

Record each result with case, cut offset, boot count, old/new generation, outcome, minimum heap and trace reference. Physical tests remain outstanding.
