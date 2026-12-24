#!/usr/bin/env python3
# MIT license; Copyright (c) 2024 Damien P. George

import argparse
import sys
import glob
import os
import subprocess
import serial.tools.list_ports
import datetime
import time
import serial_test

sys.path.append("../tools/mpremote")
from mpremote.transport_serial import SerialTransport
import mpremote.commands
import mpremote.mip

WLAN_SSID = os.getenv("WLAN_SSID")
WLAN_PASS = os.getenv("WLAN_PASS")

if not WLAN_SSID or not WLAN_PASS:
    print("WLAN_SSID and/or WLAN_PASS not provided")

with open("feature_check/target_info.py", "rb") as f:
    TARGET_INFO_CHECK = f.read()


class Target:
    def __init__(self, device, serial_number):
        self.device = device
        self.device_suffix = device.split("/")[-1]
        self.serial_number = serial_number
        self.port = None
        self.build = None
        self.machine = None
        self.can_import_mpy = None
        self.has_vfs = None
        self.has_filesystem = None
        self.has_unittest = None
        self.has_wlan = None
        self.has_wlan_connected = False
        self.has_ble = None
        self.has_espnow = False

    def info(self):
        features = ""
        if self.can_import_mpy:
            features += " import-mpy"
        if self.has_wlan:
            features += " WLAN"
        if self.has_ble:
            features += " BLE"
        return f"{self.device} {self.port} {self.build} {self.arch}{features} {self.version}"

    def detect_features(self):
        t = SerialTransport(self.device)
        t.enter_raw_repl()
        t.exec("import sys")
        sys_info = t.eval(
            "(sys.platform, getattr(sys.implementation, '_build', 'UNKNOWN'), sys.implementation._machine, sys.version)"
        )
        self.port, self.build, self.machine, self.version = sys_info
        self.can_import_mpy = t.eval("hasattr(sys.implementation, '_mpy')")
        _, self.arch, *_ = str(t.exec(TARGET_INFO_CHECK), "ascii").strip().split()
        if self.arch == "None":
            self.arch = None
        self.has_vfs = try_import(t, "vfs")
        self.has_filesystem = self.has_vfs and t.eval("len(vfs.mount())")
        self.has_unittest = try_import(t, "unittest")
        self.has_wlan = try_import(t, "network") and t.eval("hasattr(network, 'WLAN')")
        self.has_ble = try_import(t, "bluetooth") and t.eval("hasattr(bluetooth, 'BLE')")
        self.has_espnow = try_import(t, "espnow")
        t.close()

    def setup_wlan(self):
        t = SerialTransport(self.device)
        t.enter_raw_repl()
        rtc_set(self, t)
        if self.has_filesystem:
            for file in (
                glob.glob("net_inet/*.der")
                + glob.glob("net_inet/*.pem")
                + glob.glob("multi_net/*.der")
            ):
                put_file(t, *file.rsplit("/", 1))
        self.has_wlan_connected = wlan_connect(self, t)
        t.close()


def map_device_name(d):
    if d[0] == "a" and d[1:].isdigit():
        return "/dev/ttyACM" + d[1:]
    if d[0] == "u" and d[1:].isdigit():
        return "/dev/ttyUSB" + d[1:]
    return d


def detect_octoprobe(device):
    t = SerialTransport(device)
    t.enter_raw_repl()
    t.exec("import os")
    is_octoprobe_infra = t.eval("hasattr(os, 'listdir')") and "OCTOPROBE" in t.eval("os.listdir()")
    t.close()
    return is_octoprobe_infra


def list_targets(args, exclude_devices):
    targets = []
    valid_serial_ports = sorted(serial.tools.list_ports.comports())
    if args:
        for device in args:
            for p in valid_serial_ports:
                if device == p.device:
                    if detect_octoprobe(device):
                        print(f"{device} Octoprobe infrastructure device")
                    targets.append(Target(device, p.serial_number))
                    break
            else:
                print(f"{device} not found")
                sys.exit(1)
    else:
        for p in valid_serial_ports:
            if p.device.startswith("/dev/ttyS"):
                # Skip invalid ttySx ports.
                continue
            if p.device in exclude_devices:
                continue
            if detect_octoprobe(p.device):
                # If no devices specified, skip Octoprobe infrastructure.
                print(f"{p.device} Octoprobe infrastructure device, skipping")
                continue
            targets.append(Target(p.device, p.serial_number))
    return targets


NATMOD_ARCHS = (
    "x86",
    "x64",
    "armv6m",
    "armv7m",
    "armv7emsp",
    "armv7emdp",
    "xtensa",
    "xtensawin",
    "rv32imc",
)
NATMOD_LIBS = ("btree", "deflate", "framebuf", "heapq", "random", "re")


def build_natmods(archs):
    if not archs:
        archs = NATMOD_ARCHS
    for arch in archs:
        for lib in NATMOD_LIBS:
            subprocess.run(
                ["make", "-C", f"../examples/natmod/{lib}", "-j8", "-B", f"ARCH={arch}"]
            )


def try_import(target, module):
    return (
        target.exec(f"try:\n import {module}\n print(True)\nexcept:\n print(False)").strip()
        == b"True"
    )


def mip_install(target, target_serial, package):
    class args:
        command = ("install",)
        packages = (package,)
        index = None
        target = None
        mpy = True

    class state:
        transport = target_serial
        did_action = lambda: None
        ensure_raw_repl = lambda: target_serial.enter_raw_repl()

    mpremote.mip.do_mip(state, args)


def rtc_set(target, serial):
    now = datetime.datetime.now()
    time.sleep(1 - now.microsecond * 1e-6)
    now = datetime.datetime.now()
    print(target.device, "set time to", now)
    timetuple = "({}, {}, {}, {}, {}, {}, {}, {})".format(
        now.year,
        now.month,
        now.day,
        now.weekday(),
        now.hour,
        now.minute,
        now.second,
        now.microsecond,
    )
    serial.exec("import machine;machine.RTC().datetime({})".format(timetuple))


def put_file(target_serial, path, file):
    class state:
        transport = target_serial

    mpremote.commands.do_filesystem_cp(state, os.path.join(path, file), ":" + file, False, True)


def wlan_connect(target, target_serial):
    print(f"{target.device} connecting to {WLAN_SSID}... ", end="")
    sys.stdout.flush()
    out = target_serial.exec(f"""
import sys, machine, network, time
wl = network.WLAN()
wl.active(1)
if not wl.isconnected() or wl.config('essid') != '{WLAN_SSID}':
    wl.disconnect()
    wl.connect('{WLAN_SSID}', '{WLAN_PASS}')
    t0 = time.ticks_ms()
    print('connect')
    while not wl.isconnected() and time.ticks_diff(time.ticks_ms(), t0) < 10_000:
        machine.idle()
""")
    isconnected, ifconfig = target_serial.eval("(wl.isconnected(), wl.ifconfig())")
    if isconnected:
        print(ifconfig[0])
    else:
        print("FAIL")
    return isconnected


def do_test(test_group_name, cmd, targets=None):
    # Add test instance(s) and result dir arguments.
    if targets:
        cmd_extra = []
        result_dir = f"results_{test_group_name}"
        for target in targets:
            cmd_extra.extend(["-t", f"{target.device}"])
            result_dir += f"_{target.device_suffix}"
        cmd_extra.extend(["--result-dir", result_dir])
        cmd = cmd[0:1] + cmd_extra + cmd[1:]

    # Print command that will be run.
    print("-" * 16, test_group_name, "-" * 16)
    print("RUN", " ".join(cmd))

    # Run test.
    try:
        result = subprocess.run(cmd)
        if result.returncode == 0:
            print("PASS")
        else:
            print(f"ERROR returncode={result.returncode}")
        time.sleep(2)
    except KeyboardInterrupt:
        print("INTERRUPT")
        time.sleep(2)


def run_multitests_p2(targets, tests):
    test_group_name = tests[0].split("/", 1)[0]
    cmd = ["./run-multitests.py", "-p2"]
    do_test(test_group_name, cmd + tests, targets)


def run_multitests_on_two_targets(targets, tests):
    if len(targets) == 1:
        return
    test_group_name = tests[0].split("/", 1)[0]
    cmd = ["./run-multitests.py"]
    for i in range(len(targets)):
        target0 = targets[i]
        target1 = targets[(i + 1) % len(targets)]
        do_test(test_group_name, cmd + tests, [target0, target1])


ALL_TEST_CODES = "syhmnwb"

TEST_CODE_NAME = {
    "s": "serial",
    "y": "bytecode",
    "h": "hardware",
    "m": "via-mpy",
    "n": "native",
    "w": "wlan",
    "b": "ble",
}


def main():
    cmd_parser = argparse.ArgumentParser(description="Run all tests on hardware targets")
    cmd_parser.add_argument(
        "--build-natmods", action="store_true", help="build all/selected natmods"
    )
    cmd_parser.add_argument(
        "-s", "--tests", default=ALL_TEST_CODES, help="tests to run: " + ALL_TEST_CODES
    )
    cmd_parser.add_argument(
        "-r", "--reference", default=None, help="reference device for WLAN and BLE tests"
    )
    cmd_parser.add_argument("test_instances", nargs="*", help="target devices to test")
    args = cmd_parser.parse_args()

    if args.build_natmods:
        build_natmods(args.test_instances)
        return

    selected_tests = args.tests
    for test_code in selected_tests:
        if test_code not in ALL_TEST_CODES:
            print(f"{test_code} is not a valid test code")
            sys.exit(1)

    select_serial = "s" in selected_tests
    select_bytecode = "y" in selected_tests
    select_hardware = "h" in selected_tests
    select_via_mpy = "m" in selected_tests
    select_native = "n" in selected_tests
    select_wlan = "w" in selected_tests
    select_ble = "b" in selected_tests
    select_espnow = True

    print("Selected tests:", ", ".join(TEST_CODE_NAME[t] for t in selected_tests))

    ref_target = None
    if args.reference:
        ref_device = map_device_name(args.reference)
        ref_target = Target(ref_device, "")
        ref_target.detect_features()
        print()
        print("=" * 64)
        print("REFERENCE")
        print(ref_target.info())
        if select_wlan and ref_target.has_wlan:
            ref_target.setup_wlan()

    print()
    print("=" * 64)
    print("TARGETS TO BE TESTED")

    selected_devices = [map_device_name(d) for d in args.test_instances]
    targets = list_targets(selected_devices, [ref_target.device] if ref_target else [])

    for target in targets:
        target.detect_features()

    for target in targets:
        print(target.info())

    print()

    tests_natmod = sorted(
        file for file in glob.iglob("extmod/*.py") if file.split("/")[1].startswith(NATMOD_LIBS)
    )
    tests_multi_net = sorted(file for file in glob.iglob("multi_net/*.py"))
    tests_multi_wlan = sorted(file for file in glob.iglob("multi_wlan/*.py"))
    tests_multi_bluetooth = sorted(
        file for file in glob.iglob("multi_bluetooth/*.py") if "/stress_" not in file
    )
    tests_multi_espnow = sorted(file for file in glob.iglob("multi_espnow/*.py"))
    tests_multi_net_no_tls = sorted(
        file
        for file in tests_multi_net
        if file.startswith(("multi_net/asyncio_tcp_", "multi_net/tcp_", "multi_net/udp_"))
    )

    # Remove existing results for all given targets.
    for target in targets:
        for result_dir in glob.iglob(f"results_*{target.device_suffix}*"):
            for f in glob.iglob(os.path.join(result_dir, "*")):
                os.remove(f)

    try:
        for target in targets:
            print("=" * 64)
            print("TEST")
            print(target.info())
            print(target.machine, "--", target.version)

            # Install unittest if needed.
            if target.has_filesystem and not target.has_unittest:
                t = SerialTransport(target.device)
                mip_install(target, t, "unittest")
                t.close()

            run_tests_cmd = ["./run-tests.py"]
            run_tests_native_cmd = run_tests_cmd + ["--via-mpy", "--emit", "native"]
            run_tests_target = [target]

            if select_serial:
                print("-" * 16, "serial", "-" * 16)
                serial_test.test_passed = True
                try:
                    serial_test.do_test(target.device)
                except serial_test.TestError:
                    pass
                except KeyboardInterrupt:
                    print("INTERRUPT")
                    time.sleep(2)

            if select_bytecode:
                do_test("bytecode", run_tests_cmd, run_tests_target)

            if select_via_mpy and target.can_import_mpy:
                port_specific = []
                if target.port == "esp8266":
                    # extreme_exc has a stack overflow and crashes the device
                    port_specific.extend(("--exclude", "extreme_exc"))
                do_test("mpy", run_tests_cmd + ["--via-mpy"] + port_specific, run_tests_target)

            if select_native and target.arch is not None:
                do_test("native", run_tests_native_cmd, run_tests_target)
                do_test("natmod", ["./run-natmodtests.py"] + tests_natmod, run_tests_target)

            if select_hardware:
                run_cmds = [("", run_tests_cmd)]
                if select_native and target.arch is not None:
                    run_cmds.append(("_native", run_tests_native_cmd))
                for run_name, run_cmd in run_cmds:
                    do_test(
                        "extmod_hardware" + run_name,
                        run_cmd + ["-d", "extmod_hardware"],
                        run_tests_target,
                    )
                    if target.port == "alif":
                        do_test(
                            "alif_hardware" + run_name,
                            run_cmd + ["-d", "ports/alif_hardware", "-e", "flash_test"],
                            run_tests_target,
                        )
                    if target.port == "pyboard":
                        do_test(
                            "stm32_hardware" + run_name,
                            run_cmd + ["-d", "ports/stm32_hardware"],
                            run_tests_target,
                        )

            if select_wlan and target.has_wlan:
                target.setup_wlan()
                if target.has_wlan_connected:
                    tests_net = tests_multi_net
                    if target.port == "esp8266":
                        tests_net = tests_multi_net_no_tls
                    do_test(
                        "net", run_tests_cmd + ["-d", "net_hosted", "net_inet"], run_tests_target
                    )
                    run_multitests_p2([target], tests_net)
                    if ref_target and ref_target.has_wlan_connected:
                        run_multitests_p2([target, ref_target], tests_net)
                        run_multitests_p2([target, ref_target], tests_multi_wlan)

            if select_ble and target.has_ble:
                if ref_target and ref_target.has_ble:
                    run_multitests_p2([target, ref_target], tests_multi_bluetooth)

        targets_wlan = [t for t in targets if t.has_wlan_connected]
        if select_wlan and targets_wlan:
            print("=" * 64)
            run_multitests_on_two_targets(targets_wlan, tests_multi_net)
            run_multitests_on_two_targets(targets_wlan, tests_multi_wlan)

        targets_ble = [t for t in targets if t.has_ble]
        if select_ble and targets_ble:
            print("=" * 64)
            run_multitests_on_two_targets(targets_ble, tests_multi_bluetooth)

        targets_espnow = [t for t in targets if t.has_espnow]
        if select_espnow and targets_espnow:
            print("=" * 64)
            run_multitests_on_two_targets(targets_espnow, tests_multi_espnow)

    except KeyboardInterrupt:
        print("INTERRUPT")


if __name__ == "__main__":
    main()
