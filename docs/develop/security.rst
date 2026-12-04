.. _security:

Security policy
===============

This page describes MicroPython's security policy. It covers what is in scope,
how to report a vulnerability, how reports are handled, which parts of
MicroPython are memory safe, and which features opt out of that.

Scope
-----

This policy covers the MicroPython core (``py/``, ``extmod/``, ``shared/``),
the maintained ports under ``ports/``, ``mpy-cross``, the tools under
``tools/`` such as ``mpremote``, and the packages in
`micropython-lib <https://github.com/micropython/micropython-lib>`__, whether
they are frozen into an official build or installed with ``mip``. Code you have
modified from an official release is out of scope.

We only cover security vulnerabilities affecting actively maintained ports
(:doc:`Tier 1 and Tier 2 </develop/support_tiers>`). Tier 3 ports are not
actively maintained and are out of scope.

Security vulnerabilities in MicroPython are most likely reached through bugs
triggered by untrusted input that is passed to standard functions. This includes
bugs in MicroPython's C code, as well as Python code executed by frozen modules
and micropython-lib packages. This can include memory safety bugs, but also
logic bugs that mishandle untrusted input: for example by skipping TLS
certificate checks, allowing path traversal, or parsing a protocol incorrectly.

We are particularly interested in reports where untrusted input, such as
network data or a file, causes memory corruption. Most bugs where well-formed
Python code can trigger memory corruption via external input are in scope as
security vulnerabilities. An exception is Python code that interacts with the
features listed in :ref:`security_unmanaged`, as these Python functions are
inherently not memory safe.

Any bug which requires execution of attacker controlled Python code or
``.mpy`` bytecode is generally out of scope as a security vulnerability.
MicroPython has no language-level sandboxing features and there are
:ref:`built-in features that allow low-level access to device memory or the
operating system <security_unmanaged>`, so arbitrary Python code execution
capability already allows full access.

Similarly, issues arising from loading untrusted and malformed ``.mpy`` files
(see :ref:`security_mpy`) are out of scope. Any vulnerability that requires an
attacker to have unrestricted write access to the MicroPython file system is
also out of scope (because the attacker can write an untrusted ``.py`` or
``.mpy`` file in place of a built-in module.)

Attacks which require physical access to the device running MicroPython
(glitching, physical side channels, etc) are also out of scope. Protecting a
device running MicroPython against physical access depends entirely on the
security features of the particular hardware platform.

Third-party code
~~~~~~~~~~~~~~~~

Issues originating in third-party code vendored under ``lib/`` (eg mbedtls) or
in a vendor SDK (eg ESP-IDF) should be reported to that project first. Several
MicroPython-attributed CVEs have been dependency issues of this kind
(CVE-2025-59438 in mbedtls, CVE-2020-12638 in the ESP-IDF Wi-Fi stack). The
upstream project is where the fix is coordinated.

We still want to know about them. If a dependency issue affects an official
MicroPython build, link the upstream report or CVE in a public security report,
or report it privately if confidential handling is warranted. We will assess
the affected ports and releases, track the required update, and publish any
MicroPython-specific remediation.

Reporting a vulnerability
-------------------------

Most security issues should be reported publicly using the `security report
form <https://github.com/micropython/micropython/issues/new?template=security.yml>`_.
It applies the ``security-related`` label and lets the issue and its fix be
discussed in the open.

If you believe an issue is readily exploitable, has high impact, or otherwise
needs confidential handling, use GitHub's `private vulnerability reporting
<https://github.com/micropython/micropython/security/advisories/new>`_ instead.
This opens a draft security advisory visible only to you and the maintainers,
with an optional temporary private fork for developing a fix before anything
is disclosed. If you cannot use GitHub, email contact@micropython.org. Do not
disclose the details publicly while a report is handled privately. If you are
unsure which route is appropriate, use the private advisory.

What to include
~~~~~~~~~~~~~~~

Please include:

* The affected version (shown in the startup banner after boot or a soft reset,
  ``Ctrl-D``, in the REPL) or commit hash, and whether you are running an
  official build or a modified one.
* The affected port, board, and any non-default build configuration
  (``mpconfigport.h`` / ``mpconfigboard.h`` options, native modules,
  ``MICROPY_PREVIEW_VERSION_2``).
* Where practical, a minimal reproducible example pasted directly into the
  report, with the steps to run it and the observed result.
* For sanitizer-based reports, the full sanitizer trace, together with the
  compiler version and the build command and options used to produce it.
* The impact: what an attacker gains, and what access they need to trigger it
  (eg the ability to run arbitrary Python at the REPL, load an untrusted
  ``.mpy``, or supply input to a specific API).
* Any mitigation or workaround you are aware of.

If you cannot reproduce the issue, report the source analysis and what remains
unverified. A working exploit is not needed. Test only devices and systems you
own or are authorised to test, and avoid destructive proof-of-concept payloads.
Share sensitive details through the private reporting channel when appropriate.
Reporting is expected to follow the project `Code of Conduct
<https://github.com/micropython/micropython/blob/master/CODEOFCONDUCT.md>`_.

Handling reports
----------------

The timelines below are best-effort targets and aren't contractual guarantees.
We aim to:

1. Acknowledge your report within 7 days.
2. Triage it, confirming the issue, determining affected versions and assessing
   severity, then share our assessment with you.
3. Publish the fix and, where warranted, request a CVE.

For public reports, we develop and review the fix in the open. For reports
handled privately, we keep the details confidential until the fix is published
or the agreed disclosure date is reached.

Security reports normally remain on the `public issue tracker under the
security-related label
<https://github.com/micropython/micropython/issues?q=label%3Asecurity-related>`__.
This is the project's public record of security issues. Reports received
privately are assessed to decide whether confidential handling is warranted.
When it is not, we may ask the reporter to open a public issue, or publish the
advisory, so the fix can be reviewed in the open.

Disclosure and embargo
~~~~~~~~~~~~~~~~~~~~~~

For reports handled privately, we practise coordinated disclosure and ask that
you give us a reasonable opportunity to fix the issue before disclosing it
publicly. Our target embargo is at most 90 days from acknowledgement, and we
will aim to agree a public disclosure date with you. If an issue is being
actively exploited, we may bring disclosure forward.

CVEs
~~~~

When a security issue is identified through a public report, private report,
testing, normal development, or retrospective review, we assess whether it
warrants a CVE. Where appropriate, we request one through GitHub's security
advisory workflow, which assigns CVEs under its own CVE Numbering Authority,
and include it with the published fix when assigned. An upstream CVE normally
remains the identifier for a dependency vulnerability. MicroPython may request
a separate CVE when its integration, configuration, or release handling
creates a distinct vulnerability that users need to track separately.

CVEs are assigned against tagged releases. A fix that has only landed on an
unreleased ``-preview`` or development snapshot is tracked as a fix commit
until it ships in a release.

When assessing whether an issue warrants a CVE, consider:

* **Access:** What input can an attacker realistically control, and how does it
  reach the affected code? Distinguish untrusted data processed by an
  application from arbitrary Python execution, which is generally out of scope
  as described above.
* **Impact:** What security consequence is credible in that use of the affected
  code? For example, consider memory corruption, disclosure of data, bypass of
  security checks, or denial of service.
* **Affected versions:** Which releases, ports and configurations are affected,
  and which release contains the fix, if known?
* **Evidence:** Where safe and practical, reproduce the issue at runtime on a
  representative affected build. Source analysis is also useful when
  reproduction is not practical. A working exploit is not required;
  distinguish observed behaviour from assumptions and record what remains
  uncertain.

Credit
~~~~~~

We do not run a paid bug-bounty programme, but we credit reporters with the
published fix or CVE unless you ask us not to.

Supported versions
------------------

Security fixes are applied to the latest release and the current development
branch. MicroPython has a single release line with no long-term-support
branches, so a deployed device gets fixes by upgrading. See
:ref:`releaseandversioning`.

The security model
------------------

MicroPython compiles Python code to bytecode and runs it in a virtual machine
(VM) written in C. Python code executes with the privileges of the MicroPython
operating system process or the embedded device context, and can be written to
obtain full access to the underlying operating system or embedded device's
resources. Security for a firmware or program executing in MicroPython relies
on the Python code being written in a way that validates input and doesn't
access underlying resources in a way that an attacker could exploit.

A security issue in a Python firmware or program becomes a MicroPython security
issue if the Python code can be written correctly but it still corrupts memory,
or exposes resources or control to an attacker due to a bug.

Ordinary Python code has no pointers and cannot read or write arbitrary memory
addresses. The VM checks every access, so a bug in the application raises an
exception (``IndexError``, ``MemoryError``, ``RuntimeError``, and so on) instead
of corrupting memory.

For code that doesn't use the features below, memory-safety bugs can therefore
only come from MicroPython's own C code (the compiler, VM, object model, VFS,
and the modules that access hardware), not from the application.

.. _security_unmanaged:

Features that bypass memory safety
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The following features exist to give Python code direct access to memory,
hardware registers, flash or machine code. The VM does not check what this code
does, so it can read or write anything C code could. Code that uses these
features should be reviewed as if it were C, and securing it is the firmware
author's responsibility:

* ``machine.mem8`` / ``machine.mem16`` / ``machine.mem32``: direct, unchecked
  memory and register access.
* ``uctypes``: ``uctypes.struct()``, ``uctypes.bytes_at()`` and
  ``uctypes.bytearray_at()`` read and write arbitrary memory addresses, with no
  bounds checking against the real size of the target.
* ``@micropython.viper``: native code emitter. It exposes raw ``ptr``, ``ptr8``,
  ``ptr16`` and ``ptr32`` types with no bounds checking.
* ``@micropython.asm_thumb``, ``@micropython.asm_rv32`` and
  ``@micropython.asm_xtensa``: inline assembly.
* Native C extension modules (``dynruntime.h`` / ``.mpy`` native modules).
* Raw flash and block device access, such as ``esp32.Partition``, ``rp2.Flash``
  and ``pyb.Flash``: writes can overwrite the firmware, frozen code or the
  filesystem.

.. _security_mpy:

Loading untrusted bytecode
~~~~~~~~~~~~~~~~~~~~~~~~~~

MicroPython checks ``.mpy`` files for compatibility, but does not validate them
as safe to execute. A malformed or modified file can crash MicroPython or
corrupt memory, and an ``.mpy`` file can contain executable Python bytecode or
native code. Therefore untrusted ``.mpy`` files are never safe to execute. A
product that stores or receives ``.mpy`` files must protect them from
modification, as it would a firmware image.

Frozen modules are built into the firmware image, so they can only be changed
by someone who can update the firmware. ``.mpy`` files in ROMFS or on the
filesystem, including those deployed with ``mpy-cross`` and ``mpremote``, can
be changed by anyone with REPL, ``mpremote`` or file access to the device, so
they are only as trusted as that access.

Isolation
~~~~~~~~~

MicroPython does not use a Memory Protection Unit to isolate Python tasks from
each other or from the interpreter, and its stack-overflow protection
(``MICROPY_STACK_CHECK``) is a software counter check. Devices requiring
hardware-enforced isolation between mutually distrusting components must not
rely on the VM boundary alone to provide it.

MicroPython also has no language-level sandboxing or isolation features. For
example, there is no supported way to disable particular built-in Python
modules at runtime.

Development practices
---------------------

All changes are submitted as pull requests and reviewed before merge, including
for memory handling and untrusted input. CI runs the test suite under
AddressSanitizer and UndefinedBehaviorSanitizer on the unix and WebAssembly
ports for core changes (see ``.github/workflows/`` for the current set of
checks). The project does not currently run continuous fuzzing.

Guidance for product developers
-------------------------------

If you are shipping a product on MicroPython:

* **Control what code the device runs.** Most MicroPython security reports need
  an attacker to run Python code of their choosing. A device that disables the
  REPL and only runs code from protected storage avoids that. Exposing a REPL,
  or accepting ``.mpy`` files or scripts that anyone can write, makes attacks
  much easier.
* **Review uses of features that bypass memory safety.** Code in the
  application or build that uses the features listed in
  :ref:`security_unmanaged` should be reviewed like C code.
* **Pin and track releases.** MicroPython has a single release line and fixes
  aren't backported, so getting a fix onto a device means upgrading to a newer
  release. See :ref:`releaseandversioning`.
* **Watch for security fixes.** There's no list of downstream vendors that
  get notified. Fixes are published through the `security-related label
  <https://github.com/micropython/micropython/issues?q=label%3Asecurity-related>`__,
  GitHub security advisories and the release notes, so watch those. If a
  private report affects a particular port or board, we may bring in its
  maintainers or vendor before disclosure.
