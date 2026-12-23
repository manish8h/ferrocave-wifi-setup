#include "ConfigService.h"

#if defined(FERROCAVE_DEV_MODE)

#include <Preferences.h>
#include <string.h>

void runConfigServiceSelfTest() {

    using namespace FerroCave;

    unsigned int passed = 0;
    unsigned int failed = 0;

    auto check = [&](bool result, const char* name) {

        if (result) {
            passed++;
            Serial.printf("[SERVICE TEST] PASS: %s\n", name);
        } else {
            failed++;
            Serial.printf("[SERVICE TEST] FAIL: %s\n", name);
        }
    };

    auto clearTestStorage = []() {

        Preferences test;

        if (!test.begin("fcsvctest", false)) {
            return false;
        }

        bool result = test.clear();

        test.end();

        return result;
    };

    Serial.println(
        "[SERVICE TEST] Starting configuration service tests."
    );

    bool prepared = clearTestStorage();

    check(prepared, "Test namespace preparation");

    if (!prepared) return;

    ConfigStore store("fcsvctest");
    ConfigService service("fcsvctest");

    DeviceConfig initial{};

    ConfigStore::initialize(initial);

    ConfigStore::setString(
        initial.ssid,
        sizeof(initial.ssid),
        "FerroCave-Test"
    );

    ConfigStore::setString(
        initial.wifiPassword,
        sizeof(initial.wifiPassword),
        "DummyWifi123"
    );

    ConfigStore::setString(
        initial.hostname,
        sizeof(initial.hostname),
        "ferrocave-test"
    );

    ConfigStore::setString(
        initial.adminPassword,
        sizeof(initial.adminPassword),
        "DummyAdmin123"
    );

    ConfigStore::seal(initial);

    check(
        !service.begin(),
        "Empty configuration rejected"
    );

    check(
        service.commit(initial) ==
            CommitResult::NotReady,
        "Uninitialized write rejected"
    );

    check(
        store.save(initial),
        "Initial test configuration saved"
    );

    check(
        service.begin(),
        "Configuration service initialized"
    );

    check(
        service.generation() == 1 &&
        service.activeSlot() == 'A',
        "Initial generation and slot"
    );

    DeviceConfig candidate{};

    check(
        service.snapshot(candidate),
        "Configuration snapshot created"
    );

    DeviceConfig stale = candidate;

    ConfigStore::setString(
        candidate.hostname,
        sizeof(candidate.hostname),
        "ferrocave-test-v2"
    );

    check(
        service.commit(candidate) ==
            CommitResult::Success,
        "Verified configuration commit"
    );

    check(
        service.generation() == 2 &&
        service.activeSlot() == 'B',
        "Generation increment and slot switch"
    );

    check(
        service.hostname() == "ferrocave-test-v2",
        "RAM configuration updated"
    );

    check(
        service.ssid() == "FerroCave-Test" &&
        service.wifiPassword() == "DummyWifi123" &&
        service.adminPassword() == "DummyAdmin123",
        "Unchanged credentials preserved"
    );

    check(
        service.commit(stale) ==
            CommitResult::StaleConfiguration,
        "Stale candidate rejected"
    );

    DeviceConfig legacyHostname{};

    service.snapshot(legacyHostname);

    ConfigStore::setString(
        legacyHostname.hostname,
        sizeof(legacyHostname.hostname),
        "FerroCave-DNS"
    );

    check(
        ConfigService::validateFields(legacyHostname),
        "Legacy uppercase hostname accepted"
    );

    DeviceConfig invalid{};

    service.snapshot(invalid);

    memset(invalid.ssid, 0, sizeof(invalid.ssid));

    check(
        service.commit(invalid) ==
            CommitResult::InvalidCandidate,
        "Empty SSID rejected"
    );

    service.snapshot(invalid);

    ConfigStore::setString(
        invalid.adminPassword,
        sizeof(invalid.adminPassword),
        "short"
    );

    check(
        service.commit(invalid) ==
            CommitResult::InvalidCandidate,
        "Short admin password rejected"
    );

    service.snapshot(invalid);

    ConfigStore::setString(
        invalid.hostname,
        sizeof(invalid.hostname),
        "-invalid-host"
    );

    check(
        service.commit(invalid) ==
            CommitResult::InvalidCandidate,
        "Invalid hostname rejected"
    );

    service.snapshot(invalid);

    memset(
        invalid.hostname,
        'x',
        sizeof(invalid.hostname)
    );

    check(
        service.commit(invalid) ==
            CommitResult::InvalidCandidate,
        "Unterminated field rejected"
    );

    check(
        service.generation() == 2,
        "Rejected writes preserve generation"
    );

    DeviceConfig previous{};

    check(
        store.readRecord("slotA", previous) &&
        previous.generation == 1 &&
        strcmp(previous.hostname,
               "ferrocave-test") == 0,
        "Previous configuration preserved"
    );

    ConfigService reopened("fcsvctest");

    check(
        reopened.begin() &&
        reopened.generation() == 2 &&
        reopened.hostname() == "ferrocave-test-v2",
        "Persistent configuration verified"
    );

    DeviceConfig next{};

    reopened.snapshot(next);

    ConfigStore::setString(
        next.hostname,
        sizeof(next.hostname),
        "ferrocave-test-v3"
    );

    check(
        reopened.commit(next) ==
            CommitResult::Success &&
        reopened.generation() == 3 &&
        reopened.activeSlot() == 'A',
        "Second commit switches back to slot A"
    );

    service.snapshot(candidate);

    check(
        service.commit(candidate) ==
            CommitResult::StaleConfiguration &&
        !service.ready(),
        "External update detected and cache invalidated"
    );

    check(
        service.begin() &&
        service.generation() == 3,
        "Service reload after invalidation"
    );

    // Simulate corruption in the isolated test namespace.

    DeviceConfig damaged{};

    bool corrupted = store.readRecord("slotA", damaged);

    if (corrupted) {

        damaged.crc32 ^= 1U;

        Preferences test;

        corrupted = test.begin("fcsvctest", false);

        if (corrupted) {

            corrupted = test.putBytes(
                "slotA",
                &damaged,
                sizeof(damaged)
            ) == sizeof(damaged);

            test.end();
        }
    }

    check(corrupted, "Simulated storage corruption");

    service.snapshot(candidate);

    check(
        service.commit(candidate) ==
            CommitResult::UnsafeStorage &&
        !service.ready(),
        "Unsafe storage write blocked"
    );

    check(
        !service.begin(),
        "Corrupted-slot fallback blocked by service"
    );

    check(
        clearTestStorage(),
        "Test namespace cleanup"
    );

    Serial.printf(
        "[SERVICE TEST] Results: %u passed, %u failed\n",
        passed,
        failed
    );
}

#endif
