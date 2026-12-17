#!/usr/bin/python
import argparse
import functools
import os
import sys
import subprocess

cached_output = functools.cache(
    functools.partial(subprocess.check_output, encoding="utf-8", errors="replace")
)

parser = argparse.ArgumentParser()
parser.add_argument("--compiler", required=True, nargs="+")
parser.add_argument("--build-dir", required=True)
parser.add_argument("--mode", required=True)
parser.add_argument("--print-plugin-name", required=False, action="store_true")
parser.add_argument("--build-plugin", required=False, action="store_true")
parser.add_argument("--verbose", required=False, action="store_true")
args = parser.parse_args()
args.compiler = tuple(args.compiler)

top = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def newer(target, *deps):
    if not os.path.exists(target):
        return True
    target_mtime = os.stat(target).st_mtime
    for dep in deps:
        dep_mtime = os.stat(dep).st_mtime
        if dep_mtime > target_mtime:
            return True
    return False


def has_gcc_plugin_support():
    if "gcc" not in cached_output(args.compiler + ("--version",), encoding="utf-8"):
        if args.verbose:
            print("Auto: Compiler {} is not gcc".format(" ".join(args.compiler)), file=sys.stderr)
        return False
    if args.verbose:
        print("Auto: Compiler {} is gcc".format(" ".join(args.compiler)), file=sys.stderr)
    plugin_h = cached_output(
        args.compiler + ("-print-file-name=plugin/include/gcc-plugin.h",)
    ).rstrip("\n")
    if not os.path.exists(plugin_h):
        print("Auto: {} does not exist for {}".format(plugin_h, args.compiler), file=sys.stderr)
        return False
    return True


def build_plugin_gcc():
    plugin_lib = cached_output(args.compiler + ("-print-file-name=plugin/cc1.exe.a",)).rstrip("\n")
    if os.path.exists(plugin_lib):
        plugin_extension = ".dll"
        plugin_extra_args = (plugin_lib,)
    else:
        plugin_extension = ".so"
        plugin_extra_args = ()
    plugin_src = os.path.join(top, "tools/micropython_checks.cc")
    checks_plugin = os.path.join(args.build_dir, "micropython_checks{}".format(plugin_extension))
    if os.altsep:
        # Backslashes create headaches
        checks_plugin = checks_plugin.replace(os.sep, os.altsep)
        plugin_src = plugin_src.replace(os.sep, os.altsep)
    if args.print_plugin_name:
        # make doesn't like backslashes
        print(checks_plugin)
    if args.build_plugin and newer(checks_plugin, plugin_src):
        plugin_h = cached_output(
            args.compiler + ("-print-file-name=plugin/include/gcc-plugin.h",)
        ).rstrip("\n")
        plugin_include = os.path.dirname(plugin_h)
        os.makedirs(args.build_dir, exist_ok=True)
        command = (
            "g++",
            "-o",
            checks_plugin,
            "-shared",
            "--std=gnu++14",
            "-fPIC",
            "-Wall",
            "-O2",
            "-fno-rtti",
            "-I",
            plugin_include,
            plugin_src,
        ) + plugin_extra_args
        if args.verbose:
            print(" ".join(command), file=sys.stderr)
        subprocess.check_call(command)


if args.mode == "auto":
    args.mode = "gcc" if has_gcc_plugin_support() else "none"

if args.mode == "none":
    if args.verbose:
        print("No plugin selected", file=sys.stderr)
    raise SystemExit

if args.mode == "gcc":
    build_plugin_gcc()
else:
    raise SystemExit("unknown plugin type {}".format(args.mode))
