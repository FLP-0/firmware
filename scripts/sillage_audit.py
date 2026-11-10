#!/usr/bin/env python3
"""Check that the Sillage radio lock and app selection are still in place.

Run from anywhere: python3 scripts/sillage_audit.py
Static checks only, to catch what a merge from upstream could bring back. Exits with 1
when a check fails. The behaviour itself is covered by scripts/sillage_host_tests.sh
and by the Sub-GHz unit tests on the device.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

REMOVED_APPS = """
esp8266_deauth wifi_deauther evil_portal ghost_esp flipper_blackhat wifi_marauder_companion
mayhem_marauder ble_spam nrf24mousejacker nrf24sniff nrf24scan subghz_bruteforcer proto_pirate
meal_pager chief_cooker ulc_brute ulc_relay ulcfkey mifare_fuzzer multi_fuzzer combo_cracker
sentry_safe em4100_generator saflip seos seader picopass magspoof weebo ami_tool fm_transmitter
hc11_modem nrf24batch uhf_rfid simultaneous_rfid_reader wardriver pocsag_pager mayhem_nannycam
lidar_emulator rolling_flaws
""".split()

# Text that only exists when an unlock or a spoofing screen is back
REMOVED_STRINGS = [
    "use_ext_range_at_own_risk",
    "ignore_default_tx_region",
    "extend_range.txt",
    "subghz_load_extended_settings",
    "SubGHz Bypass Region Lock",
    "SubGHz Extend Freq Bands",
    '"Counter Incr."',
    '"Signal Settings"',
    '"Set MAC Address"',
    '"Randomize MAC Address"',
    '"Set VID and PID"',
    '"Randomize VID and PID"',
]

# Where the radio chip may be switched to transmit at all
TX_SWITCH_ALLOWED = {
    "lib/drivers/cc1101.c",
    "lib/drivers/cc1101.h",
    "targets/f7/furi_hal/furi_hal_subghz.c",
    "applications/drivers/subghz/cc1101_ext/cc1101_ext.c",
}

SOURCE_SUFFIXES = {".c", ".h", ".cpp", ".hpp", ".fam"}

failures = []


def check(name, condition, detail=""):
    print(
        f"{'ok  ' if condition else 'FAIL'} {name}"
        + (f": {detail}" if detail and not condition else "")
    )
    if not condition:
        failures.append(name)


def read(path):
    path = ROOT / path
    return path.read_text(encoding="utf-8", errors="ignore") if path.is_file() else ""


def function_body(text, name):
    match = re.search(r"^[\w \*]*\b" + re.escape(name) + r"\([^;{]*\)\s*\{", text, re.M)
    if not match:
        return None
    depth, position = 1, match.end()
    while depth and position < len(text):
        depth += {"{": 1, "}": -1}.get(text[position], 0)
        position += 1
    return text[match.end() : position - 1]


def blank_literals(text):
    """C source with comments, strings and character constants blanked: braces and calls
    found in what is left are real ones. Lengths and line breaks are kept"""

    def blank(match):
        return re.sub(r"[^\n]", " ", match.group(0))

    return re.sub(
        r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'",
        blank,
        text,
        flags=re.S,
    )


def function_bodies(text):
    """Name, body and offset of the body of each function defined at the start of a line"""
    for match in re.finditer(r"^[A-Za-z_][\w \*]*\b(\w+)\([^;{}]*\)\s*\{", text, re.M):
        depth, position = 1, match.end()
        while depth and position < len(text):
            depth += {"{": 1, "}": -1}.get(text[position], 0)
            position += 1
        yield match.group(1), text[match.end() : position - 1], match.end()


def source_files():
    for folder in ("applications", "lib", "targets", "furi"):
        for path in (ROOT / folder).rglob("*"):
            if path.suffix in SOURCE_SUFFIXES and path.is_file():
                yield path


def check_apps():
    external = ROOT / "applications/external"
    present = [app for app in REMOVED_APPS if (external / app).exists()]
    check("removed apps are absent", not present, ", ".join(present))

    manifests = "\n".join(
        path.read_text(errors="ignore") for path in external.rglob("application.fam")
    )
    appids = set(re.findall(r'appid="([^"]+)"', manifests))
    check(
        "removed appids are absent",
        not appids & set(REMOVED_APPS),
        ", ".join(appids & set(REMOVED_APPS)),
    )

    check(
        "apps are not a submodule", "applications/external" not in read(".gitmodules")
    )
    assets = external / "esp_flasher/resources/apps_data/esp_flasher/assets"
    check("ESP Flasher has no Marauder", not (assets / "marauder").exists())
    check("ESP Flasher has no Wardriver", not (assets / "wardriver").exists())
    check(
        "debug carrier app is absent",
        not (ROOT / "applications/debug/subghz_test").exists(),
    )


def check_hal():
    hal = read("targets/f7/furi_hal/furi_hal_subghz.c")

    for setter in ("extended_range", "bypass_region"):
        body = function_body(hal, f"furi_hal_subghz_set_{setter}") or ""
        check(
            f"set_{setter} has no effect",
            body.strip() == "UNUSED(enabled);",
            body.strip(),
        )
        body = function_body(hal, f"furi_hal_subghz_get_{setter}") or ""
        check(
            f"get_{setter} stays false", body.strip() == "return false;", body.strip()
        )
    body = function_body(hal, "furi_hal_subghz_set_rolling_counter_mult") or ""
    check("counter step has no effect", body.strip() == "UNUSED(mult);", body.strip())
    body = function_body(hal, "furi_hal_subghz_get_rolling_counter_mult") or ""
    check("counter step stays 1", body.strip() == "return 1;", body.strip())

    switches = len(re.findall(r"\bcc1101_switch_to_tx\(", hal))
    check("internal radio has one TX switch", switches == 1, str(switches))
    # true: each switch of the chip to TX is judged again, even with a transmission open
    body = function_body(hal, "furi_hal_subghz_tx") or ""
    gate, switch = body.find("furi_hal_subghz_policy_tx_open(true)"), body.find(
        "cc1101_switch_to_tx("
    )
    check("TX switch is behind the gate", 0 <= gate < switch, body.strip()[:80])

    body = function_body(hal, "furi_hal_subghz_start_async_tx") or ""
    gate, allocation = body.find("furi_hal_subghz_policy_tx_open(false)"), body.find(
        "malloc("
    )
    check("async TX is refused before allocating", 0 <= gate < allocation)
    check(
        "async TX reads its allowance",
        "furi_hal_subghz_policy_get_tx_allowance_us()" in body,
    )

    policy = read("lib/subghz/rf_policy/rf_policy.c")
    body = function_body(hal, "furi_hal_subghz_policy_tx_open") or ""
    check(
        "the gate reads the tuned frequency each time",
        "furi_hal_subghz_get_tuned_frequency()" in body
        and "rf_policy_tx_open(" in body,
    )
    body = function_body(policy, "rf_policy_tx_open") or ""
    check(
        "an open transmission is judged again when keyed or retuned",
        "tx->open && !keying && tx->frequency_hz == tuned_hz" in body
        and "rf_policy_check(" in body,
    )
    body = function_body(hal, "furi_hal_subghz_check_tx") or ""
    check("the pre-check rounds like the chip", "rf_policy_tuned_hz(" in body)

    body = function_body(hal, "furi_hal_subghz_async_tx_refill") or ""
    check("async TX is cut at the budget", "allowance_us" in body)

    for name in ("idle", "rx", "sleep", "shutdown", "reset"):
        body = function_body(hal, f"furi_hal_subghz_{name}") or ""
        check(
            f"{name} ends the airtime count",
            "furi_hal_subghz_policy_tx_close()" in body,
        )

    body = function_body(hal, "furi_hal_subghz_load_patable") or ""
    check("PA table is checked", "rf_policy_patable_sanitize" in body)
    pa_writes = len(re.findall(r"\bcc1101_set_pa_table\(", hal))
    check("PA table has one write path", pa_writes == 1, str(pa_writes))
    for name in (
        "furi_hal_subghz_load_custom_preset",
        "furi_hal_subghz_load_registers",
    ):
        body = function_body(hal, name) or ""
        check(
            f"{name} filters the PA table",
            "furi_hal_subghz_write_preset_reg" in body
            and "cc1101_write_reg" not in body,
        )
    body = function_body(hal, "furi_hal_subghz_write_preset_reg") or ""
    check(
        "preset registers go through the filter",
        "rf_policy_preset_reg_filter(reg, &value)" in body,
    )
    header = read("lib/subghz/rf_policy/rf_policy.h")
    body = function_body(header, "rf_policy_preset_reg_filter") or ""
    check(
        "the filter drops strobes and the switch to TX after RX",
        "if(reg > 0x2EU) return false;" in body
        and "reg == 0x17U && (*value & 0x0CU) == 0x08U" in body,
    )

    gated = []
    for path in source_files():
        if re.search(r"\bcc1101_switch_to_tx\(", path.read_text(errors="ignore")):
            gated.append(path.relative_to(ROOT).as_posix())
    extra = sorted(set(gated) - TX_SWITCH_ALLOWED)
    check("no other code switches the chip to TX", not extra, ", ".join(extra))


def check_restart():
    hal = read("targets/f7/furi_hal/furi_hal_subghz.c")
    keys = read("applications/services/bt/bt_service/bt_keys_storage.c")

    check(
        "airtime record is saved each time it is charged",
        "furi_hal_subghz_policy_save(now_ms)"
        in function_body(hal, "furi_hal_subghz_policy_settle"),
    )
    check(
        "airtime record is restored at startup",
        "furi_hal_subghz_policy_restore()"
        in function_body(hal, "furi_hal_subghz_init"),
    )
    check(
        "only the stack's own key storage can clear the pairings",
        "holds_stack_buff" in function_body(keys, "bt_keys_storage_delete"),
    )


def check_external_radio():
    driver = read("applications/drivers/subghz/cc1101_ext/cc1101_ext.c")
    check(
        "external radio never opens TX",
        not re.search(r"regulation\s*=\s*SubGhzDeviceCC1101ExtRegulationTxRx", driver),
    )
    body = function_body(driver, "subghz_device_cc1101_ext_check_tx") or ""
    check(
        "external radio reports receive only",
        "SubGhzTxBlockedExternal" in body and "SubGhzTxAllowed" not in body,
    )
    for name in (
        "subghz_device_cc1101_ext_load_custom_preset",
        "subghz_device_cc1101_ext_load_registers",
    ):
        body = function_body(driver, name) or ""
        check(
            f"{name} filters its registers",
            "subghz_device_cc1101_ext_write_preset_reg" in body
            and "cc1101_write_reg" not in body,
        )
    body = function_body(driver, "subghz_device_cc1101_ext_write_preset_reg") or ""
    check(
        "external radio presets go through the filter",
        "rf_policy_preset_reg_filter(reg, &value)" in body,
    )


def check_region():
    region = read("targets/f7/furi_hal/furi_hal_region.c")
    policy = read("lib/subghz/rf_policy/rf_policy.c")
    body = function_body(region, "furi_hal_region_get") or ""
    check(
        "region is always EU",
        body.strip() == "return &furi_hal_region_eu;",
        body.strip(),
    )
    body = function_body(region, "furi_hal_region_set") or ""
    check("region cannot be set", body.strip() == "UNUSED(region);", body.strip())

    region_bands = re.findall(r"\.start = (\d+),\s*\.end = (\d+),", region)
    policy_bands = re.findall(r"\.start_hz = (\d+), \.end_hz = (\d+),", policy)
    check(
        "region table and policy agree",
        region_bands == policy_bands,
        f"{region_bands} {policy_bands}",
    )
    check(
        "duty limits match the decision",
        re.findall(r"\.duty_permille = (\d+),", policy) == ["100", "10"],
    )
    check(
        "band edge margin is set",
        "#define RF_POLICY_EDGE_MARGIN_HZ 12500U"
        in read("lib/subghz/rf_policy/rf_policy.h"),
    )
    check(
        "band edge margin is applied",
        "RF_POLICY_EDGE_MARGIN_HZ" in (function_body(policy, "rf_policy_check") or ""),
    )


def check_rolling_codes():
    transmitter = read("lib/subghz/transmitter.c")
    for name in ("subghz_transmitter_deserialize", "subghz_transmitter_yield"):
        body = function_body(transmitter, name) or ""
        check(f"{name} refuses rolling codes", "SubGhzProtocolTypeDynamic" in body)

    wrong = []
    for path in (ROOT / "lib/subghz/protocols").glob("*.c"):
        text = path.read_text(errors="ignore")
        if "rolling_counter_mult" in text and not re.search(
            r"\.type\s*=\s*SubGhzProtocolTypeDynamic", text
        ):
            wrong.append(path.name)
    check("counter protocols are all marked dynamic", not wrong, ", ".join(wrong))

    scene = read("applications/main/subghz/scenes/subghz_scene_receiver.c")
    check(
        "repeater is forced off", "subghz->repeater = SubGhzRepeaterStateOff;" in scene
    )
    # The settings file keeps its "Repeater" key so old files still load, the menu is gone
    scenes = "\n".join(
        path.read_text(errors="ignore")
        for path in (ROOT / "applications/main/subghz/scenes").glob("*.c")
    )
    check("repeater has no menu item", '"Repeater"' not in scenes)
    scene = read("applications/main/subghz/scenes/subghz_scene_set_type.c")
    check(
        "Add Manually lists static protocols only", "gen_info.type != GenData" in scene
    )
    cli = read("applications/main/subghz/subghz_cli.c")
    body = function_body(cli, "subghz_cli_command_tx_carrier") or ""
    check(
        "CLI carrier stops at the budget",
        re.search(
            r"while\([^{;]*furi_hal_subghz_tx_is_within_budget\(\)[^{;]*\)\s*\{", body
        ),
    )


# Frees that the order check below reports, read one by one and found harmless
TEARDOWN_REVIEWED = {
    # The music mutex: only the main loop and the music worker, freed just before, take it
    ("doom/doom.c", "plugin_state->music_instance->model_mutex"),
    # Its timer takes the mutex, freed after it, and never touches the queue
    ("metronome/metronome.c", "event_queue"),
}


def check_app_teardown():
    """Until its view port is removed and its timers are freed, an app's callbacks still run
    on other threads: what they use must not be freed before. Six apps were fixed for this in
    slg-008, two more since. Text order only, so each new report has to be read"""
    external = ROOT / "applications/external"
    early = []
    for path in sorted(external.rglob("*.c")):
        text = path.read_text(errors="ignore")
        if "gui_add_view_port(" not in text:
            continue
        name = path.relative_to(external).as_posix()
        bodies = list(function_bodies(blank_literals(text)))
        # The view port is removed here, or in a function of this file that is called here
        removers = [f for f, body, _ in bodies if "gui_remove_view_port(" in body]
        removed = re.compile(
            r"\b(?:gui_remove_view_port|" + "|".join(removers) + r")\("
        )
        for _, body, offset in bodies:
            added = body.find("gui_add_view_port(")
            if added < 0:
                continue
            last_timer = body.rfind("furi_timer_free(")
            for match in re.finditer(
                r"furi_(?:message_queue|mutex)_free\(([^)]*)\)", body
            ):
                if (
                    match.start() < added
                    or (name, match.group(1).strip()) in TEARDOWN_REVIEWED
                ):
                    continue
                # The draw and input callbacks run while the view port is on the GUI
                on_screen = not removed.search(body, added, match.start())
                # A timer callback runs until its timer is freed
                before_timer = match.start() < last_timer
                if on_screen or before_timer:
                    line = text.count("\n", 0, offset + match.start()) + 1
                    early.append(f"{name}:{line} {match.group(0)}")
    check(
        "apps free their queues and mutexes after the view port and the timers",
        not early,
        "; ".join(early),
    )


def check_strings():
    found = []
    for path in source_files():
        if "applications/external" in path.as_posix():
            continue
        text = path.read_text(errors="ignore")
        found += [
            f"{path.relative_to(ROOT)}: {item}"
            for item in REMOVED_STRINGS
            if item in text
        ]
    check("no unlock or spoofing screen is back", not found, "; ".join(found))

    bad_usb = read("applications/main/bad_usb/helpers/ducky_script.c")
    body = function_body(bad_usb, "ducky_set_ble_id") or ""
    check("scripts cannot set the BLE address", "->mac[" not in body)


def check_identity():
    check(
        "firmware origin is Sillage",
        'FIRMWARE_ORIGIN = "Sillage"' in read("fbt_options.py"),
    )
    check(
        "apps keep the Momentum APIs", '"FW_ORIGIN_Momentum"' in read("firmware.scons")
    )
    check("upstream license is kept", (ROOT / "LICENSE").is_file())
    check("upstream AGENTS.md is kept", (ROOT / "AGENTS.md").is_file())
    check("modification notice exists", "GPL-3.0" in read("SILLAGE.md"))
    check(
        "the identity's pack is the default",
        '.asset_pack = "Sillage"' in read("lib/momentum/settings.c")
        and (ROOT / "assets/packs/Sillage/Anims/manifest.txt").exists(),
    )
    check(
        "legal notice is on the device",
        "about_screen_sillage" in read("applications/settings/about/about.c"),
    )
    fault = read("applications/services/desktop/scenes/desktop_scene_fault.c")
    check(
        "the crash message is cut and cleaned for the screen and for the log",
        fault.count("fault_text_copy_message(") == 2
        and "%.64s" not in fault
        and "strncpy(" not in fault,
    )


def main():
    for section in (
        check_apps,
        check_hal,
        check_restart,
        check_external_radio,
        check_region,
        check_rolling_codes,
        check_app_teardown,
        check_strings,
        check_identity,
    ):
        section()
    print(f"\n{len(failures)} failed" if failures else "\nAll checks passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
