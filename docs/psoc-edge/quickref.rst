.. _psoc_edge_quickref:

.. include:: links.rst

Quick reference for the PSOC™ Edge
===================================

.. image:: img/kit-pse84-ai.png
    :alt: KIT_PSE84_AI board
    :width: 540px

The `PSOC™ Edge E84 AI Kit <https://www.infineon.com/evaluation-board/KIT-PSE84-AI>`_.

Below is a quick reference for PSOC™ Edge E84 boards. If it is your first time
working with this port it may be useful to get an overview of the microcontroller:

.. toctree::
   :maxdepth: 1
   :includehidden:

   general.rst
   installation.rst

.. note::

    You can follow the latest progress for this port in the `Infineon MicroPython
    PSOC™ Edge fork <https://github.com/Infineon/micropython-psoc-edge>`_.
    We are working to bring those features here. Meanwhile, you can try them early
    by installing the fork version.

Pins and GPIO
-------------

See :ref:`machine.Pin <machine.Pin>` for the complete Pin API reference.
This section focuses on the specific PSOC™ Edge port variations and particularities.

The constructor
^^^^^^^^^^^^^^^

The controller pin naming follows the nomenclature ``P<port>_<pin>``, where:

 - ``<port>`` is a numeric identifier for the port (e.g., 0-21 for the PSOC™ Edge E84)
 - ``<pin>`` is the pin number within that port.

Use the respective board pinout diagram to find the available pins and their locations.

This is the ``id`` that needs to be passed to the constructor in one of the following formats:

 - As a **string label**, single or double quoted: ``'P<port>_<pin>'`` or ``"P<port>_<pin>"``
 - A **pre-instantiated object** ``Pin.cpu.<pin>`` or ``Pin.board.<pin>``.

::

    from machine import Pin

    p_in  = Pin('P0_0', Pin.IN)
    p_out = Pin("P7_0", Pin.OUT, value=False)

    p = Pin(Pin.cpu.P17_1, Pin.OPEN_DRAIN)


The pre-instantiated object can be used directly without calling the constructor.
Instead, you can use ``init()`` to configure it.

::

    from machine import Pin

    pin = Pin.cpu.P17_0
    pin.init(mode=Pin.IN)


.. tip::
    Use the REPL interface to discover the available user pins, using tab for completion:

    >>> from machine import Pin
    >>> Pin.cpu.P
    P10_5           P10_7           P11_3           P12_3
    P13_0           P13_1           P13_2           P13_3
    P13_4           P13_5           P13_6           P13_7
    P14_0           P14_1           P14_2           P14_3
    P14_4           P14_5           P14_6           P14_7
    P15_0           P15_1           P15_2           P15_3
    P15_4           P15_5           P15_6           P15_7
    P16_0           P16_1           P16_2           P16_3
    P16_4           P16_5           P16_6           P16_7
    P17_0           P17_1           P17_2           P17_3
    P17_4           P17_5           P17_7           P20_3
    P20_4           P20_5           P20_6           P20_7
    P21_1           P21_2           P21_3           P21_4
    P21_5           P21_6           P21_7           P3_0
    P3_1            P6_4            P6_6            P7_0
    P7_7            P8_0            P8_1            P8_5
    P8_6            P9_0            P9_1            P9_2
    P9_3

    >>> from machine import Pin
    >>> Pin.board.
    AMIC1_CTB_INN   AMIC1_CTB_INP   AMIC1_CTB_OUT   AMIC1_CTB_REF
    AMIC2_CTB_INN   AMIC2_CTB_INP   AMIC2_CTB_OUT   AMIC2_CTB_REF
    I2C_SCL_1V8     I2C_SCL_3V3     I2C_SDA_1V8     I2C_SDA_3V3
    I2S_TX_FYSYNC   I2S_TX_MCK      I2S_TX_SCK      I2S_TX_SD
    I3C_SCL         I3C_SDA         IMU0_INT        IMU1_INT
    MAG_INT         PDM_CLK         PDM_DATA        PRESS_SENS_INT
    RADAR_INT       RADAR_RESET     RADAR_SPI_CLK   RADAR_SPI_CS
    RADAR_SPI_MISO  RADAR_SPI_MOSI  SERIAL_INT0     SERIAL_INT1
    SERIAL_INT2     SERIAL_INT3     USER_BUTTON     USER_LED1
    USER_LED2       USER_LED_B      USER_LED_G      USER_LED_R





The ``drive`` parameter accepts up to 8 levels, which set the following drive strength for the pin:

 - ``DRIVE_0``: 1mA/2mA drive current (normal/high speed IO)
 - ``DRIVE_1``: 2mA/4mA drive current (normal/high speed IO)
 - ``DRIVE_2``: 3mA/6mA drive current (normal/high speed IO)
 - ``DRIVE_3``: 4mA/8mA drive current (normal/high speed IO)
 - ``DRIVE_4``: 5mA/10mA drive current (normal/high speed IO)
 - ``DRIVE_5``: 6mA/12mA drive current (normal/high speed IO)
 - ``DRIVE_6``: 7mA/14mA drive current (normal/high speed IO)
 - ``DRIVE_7``: 8mA/16mA drive current (normal/high speed IO)

For more information about drive strength, check the PSOC™ Edge `Datasheet <pse8x_consumer_datasheet_>`_ and `Architecture Reference Manual <pse8x_arch_ref_manual_>`_.

.. note::

    The following constructor arguments and/or configuration values are NOT supported in this port:

        - ``alt``: Alternate functionality is not supported.
        - ``mode``: ``Pin.ALT``, ``Pin.ALT_OPEN_DRAIN``, and ``Pin.ANALOG`` modes are not supported.
    
    The following ``mode``- ``pull`` combinations are not supported in this port:
    
        - ``Pin.OUT`` with ``Pin.PULL_UP`` or ``Pin.PULL_DOWN``
        - ``Pin.OPEN_DRAIN`` with ``Pin.PULL_DOWN``


Methods
^^^^^^^

.. method:: Pin.irq(handler=None, trigger=(Pin.IRQ_FALLING | Pin.IRQ_RISING), priority=7)

The following parameters have port-specific behavior:

    - ``priority``: Priority values range from 7 (lowest) to 0 (highest). Default is 7.

      .. note::

          All pins on the same port share the same interrupt line. Therefore, only one priority can be set for all pins on the same port. 
          If multiple pins configure interrupts for the same port, the highest priority will be used.
          If only one pin is configured for an interrupt, its priority can be reconfigured to any value.

.. note::

    The following ``irq()`` features are not supported in this port:

        - ``trigger``: The ``Pin.IRQ_LOW_LEVEL`` and ``Pin.IRQ_HIGH_LEVEL`` triggers are not supported.
        - ``wake``: The wake parameter is currently not supported.
        - ``hard``: This parameter is ignored. It can be passed but currently has no effect.

.. note::

    **None** of the non-core methods from the Pin API are currently implemented for this port.

Signal
^^^^^^

There's a higher-level abstraction :ref:`machine.Signal <machine.Signal>`
which can be used to invert a pin. Useful for illuminating active-low LEDs
using ``Signal.on()`` or ``Signal.value(1)``.

Bitstream
------------------------------------------------

Use :func:`machine.bitstream` directly for timing-sensitive one-wire protocols::

    import machine

    pin = machine.Pin('P20_5', machine.Pin.OUT)
    # Example timings for 800 kHz class LEDs (T0H, T0L, T1H, T1L) in ns.
    timing = (400, 850, 800, 450)
    data = bytes([0x10, 0x00, 0x00])

    machine.bitstream(pin, 0, timing, data)

.. note::
    Port-specific behavior and limits on PSOC™ Edge:
    
    - Each timing value must be at least 300 ns; smaller values raise ``ValueError``.
    - If the runtime core clock is invalid (0 Hz), transmission raises ``ValueError``.

Real time clock (RTC)
---------------------

See :ref:`machine.RTC <machine.RTC>`: ::

    from machine import RTC
    import time

    irq_counter = 0

    def cback(event):
        global irq_counter
        irq_counter += 1

    rtc = RTC()
    rtc.init((2023, 1, 1, 0, 0, 0, 0, 0)) # initialise rtc with specific date and time,
                                          # eg. 2023/1/1 00:00:00
    rtc.datetime((2017, 8, 23, 2, 12, 48, 0, 0)) # set a specific date and
                                                 # time, eg. 2017/8/23 1:12:48
    rtc.datetime() # get date and time

    rtc.irq(trigger=RTC.ALARM0, handler=cback)
    rtc.alarm(1000, repeat=False) # set one-shot short alarm in ms
    rtc.alarm_left() # Read the time left for the alarm to expire
    time.sleep_ms(1008) # wait sufficient time
    print(irq_counter) # Check irq counter

    rtc.irq(trigger=RTC.ALARM0, handler=cback)
    rtc.alarm(3000, repeat=True) # set periodic short alarm in ms
    rtc.cancel() # cancel the alarm

    rtc.irq(trigger=RTC.ALARM0, handler=cback)
    rtc.alarm((2023, 1, 1, 0, 0, 1, 0, 0), repeat=False) # set one-shot longer duration alarm

    rtc.memory(b"hello") # write bytes into RTC user memory
    rtc.memory() # read bytes from RTC user memory


.. note::
    Setting a random week day in 'wday' field is not valid. The underlying library implements the logic to always
    calculate the right weekday based on the year, date and month passed. However, datetime() will not raise an error 
    for this but rather re-write the field with the last calculated actual value.

.. note::
    RTC API behavior on this port has the following specifics:

    - ``RTC()`` is a singleton constructor with no ``id`` or additional constructor arguments.
    - ``rtc.irq()`` accepts alarm trigger ``0`` (``RTC.ALARM0``); ``wake`` is not implemented.
    - ``rtc.alarm()`` accepts ``time`` and optional ``repeat``; no positional alarm ``id`` argument is used.
    - Input ``weekday`` in datetime tuples is ignored and hardware computes the weekday from date fields.
    - The current ``rtc.memory([data])`` maximum payload on KIT_PSE84_AI is 28 bytes.

.. warning::
    RTC alarm timing on this port has second-level resolution. Millisecond alarm values are accepted, but are rounded
    up to whole seconds internally.

Hardware I2C bus
----------------

See :ref:`machine.I2C <machine.I2C>` and :ref:`machine.I2CTarget <machine.I2CTarget>` for the complete I2C API reference.

Hardware I2C is available on the PSOC™ Edge E84 using the SCB (Serial Communication Block)
peripheral. The port supports both controller and target modes.

.. note::
    External pull-up resistors (typically 4.7kΩ) are required on both SCL and SDA lines.
    Only one I2C instance (controller or target) can be active at a time, as both modes
    share the same SCB peripheral and pins.


Controller mode
^^^^^^^^^^^^^^^

Use the ``I2C`` class for controller operations::

    from machine import I2C

    i2c = I2C(scl='P17_0', sda='P17_1', freq=100000)

.. note::
    The nominal Standard-mode (100 KHz) supports the range 48-100 KHz.
    The nominal Fast-mode (400 KHz) supports the range 244-400 KHz.


Target mode
^^^^^^^^^^^

Use the ``I2CTarget`` class for target operations::

    from machine import I2CTarget

    mem = bytearray([0xAA, 0xBB, 0xCC, 0xDD])
    i2c_target = I2CTarget(scl="P17_0", sda="P17_1", addr=0x43, mem=mem)


The I2CTarget implementation on PSOC™ Edge has the following port-specific details:

**Memory Addressing:**
    - ``addrsize``: 7-bit and 10-bit addresses are accepted.
    - ``mem_addrsize``: ``0`` and ``8`` are supported. The default is ``8``.
    - EEPROM-like internal address phases wider than 8 bits (16/24/32-bit ``mem_addrsize``) are not implemented.


UART
----

See :ref:`machine.UART <machine.UART>`.

The following specialization applies to this port:

Constructor
^^^^^^^^^^^^

.. class:: UART(id)

   The following parameters are supported with limited configuration:
   
   - ``bits``. Only 8 bits.

.. Note::

   These parameters are not implemented:
   
   - ``txbuf``
   - ``invert`` 


Methods
^^^^^^^

.. method:: UART.init(baudrate=9600, bits=8, parity=None, stop=1, *, ...)

    The same parameters as the constructor are supported, with the same limitations.

Timer
-----

Hardware timer using the TCPWM0 peripheral on the PSOC™ Edge. See :ref:`machine.Timer <machine.Timer>` for the standard MicroPython Timer API.

.. note::

    This port provides **32** independent hardware timer instances (IDs ``0`` to ``31``).

    - **32-bit timers**: IDs ``0`` through ``7`` (TCPWM0 counters ``0`` through ``7``).
    - **16-bit timers**: IDs ``8`` through ``31`` (TCPWM0 counters ``256`` through ``279``).

.. note::

    The timer clock is **1 MHz**. This means:

    - The minimum resolvable period is **1 µs**.
    - With ``period``, the minimum value is **1 ms**.
    - For **32-bit timers** (IDs ``0`` to ``7``), the maximum period is **4 294 967 ms** (~49.7 days).
    - For **16-bit timers** (IDs ``8`` to ``31``), the maximum period is **65 ms**.
    - With ``freq``, the minimum frequency is **1 Hz** and the maximum is **1 000 000 Hz** (1 MHz).
    - Computed period ticks must fit the selected counter width: **1-4 294 967 295** for 32-bit timers, **1-65 535** for 16-bit timers.
    - The ``hard`` parameter is supported. When ``True``, the callback executes in ISR context
      — keep it short and allocation-free (no ``print``, no heap allocation).

Complete example
^^^^^^^^^^^^^^^^

::

    from machine import Timer
    import time

    # --- Periodic soft timer (default) ---
    count = 0

    def on_tick(timer):
        global count
        count += 1
        print("tick", count)

    tim = Timer(0, mode=Timer.PERIODIC, period=500, callback=on_tick)
    time.sleep(3)          # let it fire ~6 times
    tim.deinit()

    # --- One-shot timer ---
    def on_done(timer):
        print("one-shot fired")

    tim = Timer(1, mode=Timer.ONE_SHOT, period=1000, callback=on_done)
    time.sleep(2)
    tim.deinit()

    # --- Frequency-based timer ---
    def on_freq(timer):
        print("2 Hz tick")

    tim = Timer(2, mode=Timer.PERIODIC, freq=2, callback=on_freq)
    time.sleep(3)
    tim.deinit()

    # --- Hard IRQ timer (callback runs in ISR — must be allocation-free) ---
    fired = [False]

    def on_hard(timer):
        fired[0] = True     # list index write is allocation-free

    tim = Timer(0, mode=Timer.ONE_SHOT, period=100, callback=on_hard, hard=True)
    time.sleep_ms(200)
    tim.deinit()
    print("hard fired:", fired[0])
