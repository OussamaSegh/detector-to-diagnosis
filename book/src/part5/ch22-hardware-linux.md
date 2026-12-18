# Talking to hardware from Linux {#ch22}

::: box-why
A PET DAQ also sets every SiPM's bias voltage, every channel's threshold and the delays that align
the boards, and reads temperatures, currents and error flags many times a second. All of that goes
through registers. A wrong register access is not a performance problem: it writes a bias into a
threshold or leaves an overheating detector biased. And the bias is a calibration: a SiPM's gain
moves by more than one percent per degree. MiniDAQ gets typed registers, a slow control and a
fail-safe state, tested against a simulated board.
:::

**A day in the life.** The physicist who runs the daily quality control shows you two spectra of the
same phantom, from 8:00 and 13:30. The afternoon photopeak sits at 485 keV instead of 511, the count
rate in the energy window is lower, and nothing in the logs says why. The room's air conditioning
failed at 11:00, and the detector blocks went from 25 to 29 °C. At 34 mV per degree, the breakdown
voltage of every SiPM rose by 136 mV; with the bias fixed, the overvoltage fell from 2.70 V to 2.56
V: 5% less gain, a photopeak 5% lower. The supply did exactly what it was told. By evening you have
two requirements: the bias follows the temperature, and no run starts or continues while a board is
outside its limits.

**Before you start.** Chapter 3 (threads, atomics and the memory model), Chapter 6 (ports and
adapters), Chapter 8 (SiPMs, energy resolution and the energy window), Chapter 9 (the readout link),
Chapter 15 (the hazard analysis) and Chapter 18 (test doubles). Reading: about 3.5 hours. Exercises:
6 to 8 hours. Milestone: 6 hours. If time is short, do Exercises 22.2 and 22.3 and leave 22.4 for
later.

## How Linux gives a program its hardware

### The intuition

A user-space program cannot touch hardware. Its addresses are virtual, and a device's registers are
mapped nowhere until somebody asks. There are two ways to ask:

- A kernel driver owns the device, and the program talks to it through a device file: `read`,
  `write` and `ioctl` on `/dev/something`, each a system call that the driver turns into register
  accesses. Safer and slower.
- The kernel maps the device's registers into the program's address space, and the program
  accesses them directly, with no system call per access. Fast, and every mistake is yours.

A DAQ often uses both for the same board: the data path through a driver that does DMA, the slow
control through mapped registers or a serial bus.

### The device model in five paths

Linux describes every device it knows in sysfs, a file system the kernel generates:

- `/sys/bus/pci/devices/` lists PCI devices by bus address (`0000:03:00.0`). Each has its vendor
  and device IDs, its bound driver, and one file per memory region (`resource0`, `resource1`,
  ...), which a program with the right permissions can `mmap`.
- `/dev/` holds the device files drivers create: `/dev/i2c-1` for an I2C bus, `/dev/spidev0.0` for
  a SPI device, `/dev/ttyUSB0` for a serial port, `/dev/gpiochip0` for a GPIO controller,
  `/dev/uio0` for a device given to user space.
- `/sys/class/hwmon/` collects the temperature, voltage and fan sensors that kernel drivers
  already read for you.

Which to use:

- **A kernel driver exists and does what you need** (a hwmon sensor, a network card, a USB-serial
  adapter): use its device file or sysfs attributes. You get its locking, error handling and
  maintenance by others.
- **Registers only, no DMA, no interrupts that must be fast**: map them from user space. On a PCI
  device, use the `resourceN` file in sysfs, or the UIO framework (`uio_pci_generic` for PCI, or a
  platform device on an embedded board), which also delivers interrupts: a `read` of the 4-byte
  counter from `/dev/uioN` blocks until the next interrupt.
- **DMA from user space**: VFIO, which puts the device behind the IOMMU so a wrong address in a
  descriptor cannot overwrite the kernel's memory. A device that does DMA through UIO can write
  anywhere in memory.
- **Fast and safe at once, and shared with other software**: a kernel driver, written with the
  firmware team, reviewed, and maintained as part of the product.

Figure [](#fig-ch22-paths) summarizes the four choices.

```{.figure #fig-ch22-paths src="book/figures/tikz/ch22/paths.tex" caption="Four ways from a user-space program to a device: a kernel driver's device file, a mapped PCI resource, UIO, and VFIO." alt="The acquisition service at the top reaches the detector board along four paths: a device file through a kernel driver, the sysfs resource file mapped for registers only, UIO with mapping and interrupts, and VFIO with DMA behind the IOMMU. All go through a bus box (PCIe, I2C, SPI, UART, GPIO) to the board. Notes contrast safe with fast." width="85%"}
```

::: box-regulated
A kernel driver runs with every privilege of the kernel; a bug in it can corrupt any process,
including the one that writes the patient's data. In IEC 62304 terms it is a software item of the
highest class in the system, and the segregation argument of Chapter 14 ("the data path cannot be
corrupted by the GUI") no longer holds for it. A user-space driver over UIO or VFIO keeps a defect
inside one process. Keep kernel code as small as the hardware allows, and prefer frameworks the
kernel already maintains (assumption: confirm with team whether the product ships its own kernel
modules and how they are verified).
:::

### `mmap` and what it gives you

`mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, offset)` on a device file returns a
pointer through which loads and stores reach the device. The size is rounded to whole pages, the
offset must be a multiple of the page size, and for UIO the offset selects the region (region N at
N times the page size). A PCI `resourceN` file is mapped uncached. A `resourceN_wc` file, where it
exists, is mapped write-combining, for memory such as a frame buffer where the order and size of
writes do not matter. Registers are never write-combined.

MiniDAQ's `MmioBus` opens the file with `O_SYNC`, which `/dev/mem` needs for an uncached mapping
(the `resourceN` files and UIO regions are uncached anyway), and checks size and offset before it
maps:

```{.cpp include="minidaq/include/minidaq/hw/mmio_bus.hpp" snippet="mmio"}
```

None of this needs root if the device file's permissions allow it, and that is the point: a udev
rule gives the acquisition service's user access to exactly one device (Chapter 25).

## Memory-mapped I/O

### Why every access is `volatile`

The compiler assumes memory is memory: a stored value stays until the program stores another, and
nobody else looks. So it may remove a load whose value is known, merge two stores to one address,
and read a polled status register once. For device registers every one of those assumptions is
false. Reading `status` asks the device a question; reading it twice asks twice. Writing `1` to a
reset bit and then `0` is two commands. Some reads have side effects (a FIFO register returns the
next word and advances), and some writes clear flags.

`volatile` means "this access is observable behavior". The compiler emits every volatile access,
in program order relative to other volatile accesses, with the size the type says. That is exactly
what device registers need, and all that `volatile` does:

```{.cpp include="minidaq/src/hw/mmio_bus.cpp" snippet="mmio-access"}
```

The value is read into a local `const std::uint32_t` before it goes into the `Expected`: one
volatile load, then an ordinary value. An earlier version passed `base_[address / 4]` straight to
the `Expected`, and the compiler refused: the constructor takes a reference, which cannot bind to a
volatile object. The local copy also makes the one access visible in the source.

### Why not atomics

Chapter 3 said that `volatile` is not for threads: it neither makes an access indivisible nor
orders other accesses around it. The converse holds too: atomics are not for devices. The C++
memory model describes how threads communicate, and it lets a compiler merge two adjacent relaxed
atomic stores to one object, or remove an atomic load, because no thread could tell. A device can
tell. Compilers rarely do this today, but the standard permits it, and code that depends on what
compilers rarely do is a defect waiting for an upgrade. Use `volatile` for device memory and atomics
for memory shared between threads. For a register that two threads access, use `volatile` for the
access and a mutex for the threads.

### Barriers

`volatile` orders volatile accesses as the compiler emits them; the processor may still reorder
them on their way to the device. On x86-64, accesses to uncached memory happen in program order,
so a compiler barrier is enough. On AArch64, device memory keeps accesses to one device in order,
but a store to a device may be reordered with a store to normal memory. The classic case is a DMA
descriptor written to RAM, then a doorbell register that tells the device to read it. The device
must not see the doorbell first, and on AArch64 that takes a `dmb` (data memory barrier) between
the stores. The Linux kernel's `writel` includes such a barrier and `writel_relaxed` does not; in
user space you write it yourself:

```cpp
void write_barrier() noexcept {
#if defined(__x86_64__)
  asm volatile("" ::: "memory");          // compiler barrier: x86 keeps stores in order
#elif defined(__aarch64__)
  asm volatile("dmb oshst" ::: "memory"); // stores before it are visible before stores after it
#else
#error "write_barrier() needs the store barrier of this architecture"
#endif
}
```

The `#error` is deliberate. A barrier that silently does nothing on a new architecture passes every
test on the old one.

### Posted writes

A PCIe write is posted: the processor hands it to the bus and continues, and the write reaches the
device later. A read from the same device cannot overtake earlier writes to it, so reading a
register of that device afterwards confirms that a write arrived. Two consequences matter in a
DAQ:

- Timing a write ("the bias was enabled at time t") measures when the processor issued it, not
  when the board executed it.
- A write to a device that has gone (unplugged, powered off, or dropped off the link) does not
  fail; it disappears. The next read returns all ones, `0xFFFFFFFF`, as a PCIe read of a missing
  device does.

So MiniDAQ reads the board's identity register at the start of every cycle and treats all ones as
"the device may have gone", not as data.

::: box-mistakes
- Accessing registers through a plain pointer. The code works in a debug build and fails at `-O2`,
  where the compiler removes the second read of a status register.
- Using `std::atomic` on mapped device memory, or `memcpy` to copy a block of registers. Neither
  guarantees the size, the number or the order of the accesses the device sees.
- Reading a 32-bit register as two 16-bit halves, or a 64-bit counter as two 32-bit words without
  a latch: the value can change between the halves.
- A read-modify-write of a register whose bits clear when written as 1. Writing the value back
  clears every flag that was set, including the ones you have not handled.
- Trusting a write because it returned. On PCIe it returned before it arrived, and a lost device
  loses it without an error.
:::

## Register maps from one specification

### The intuition

A board's register map is an interface between two teams, and like Chapter 9's readout word format
it changes: the firmware team adds a register, moves a field, makes a bit write-1-to-clear. A
software copy written by hand from a PDF drifts, and the first sign is a board that does something
strange. The cure is one source from which both sides are generated. Industry has standard formats,
SystemRDL 2.0 (Accellera) and IP-XACT (IEEE 1685), with compilers that generate firmware, C headers
and documents. For a few dozen registers a simpler format and a small generator do the same job, as
in MiniDAQ. If your firmware team already has a SystemRDL or IP-XACT description, generate from
that.

### The specification

MiniDAQ's front-end board (FEB) is a simulated board with one bias channel, one temperature sensor
and eleven registers. Its map is a TOML file, read by Python's standard library:

```toml
[[register]]
name = "control"
address = 0x008
access = "rw"
reset = 0x00000000
description = "Switches; the bias supply ramps to BIAS_SETPOINT when BIAS_ENABLE is set."
fields = [
  { name = "bias_enable", lsb = 0, width = 1, description = "1: the bias supply is on" },
  { name = "trigger_enable", lsb = 1, width = 1, description = "1: the board sends data" },
  { name = "soft_reset", lsb = 31, width = 1, description = "Write 1: reset; reads as 0" },
]
```

Four kinds of access cover nearly every register:

- `ro`: read only (identity, status, measured values);
- `rw`: settings that read back what was written;
- `wo`: commands whose reads mean nothing;
- `rw1c`: flags the hardware sets and software clears by writing 1. Writing 0 leaves a flag alone,
  so software clears exactly the flags it has handled.

The generator, `tools/regmap_gen.py`, checks the specification before it writes anything:
addresses aligned and distinct, fields inside 32 bits and not overlapping, no reset bit outside the
fields. It writes a C++ header and a Markdown table (`docs/hw/feb-register-map.md`), and the test
`docs.regmap` fails while either differs from what the specification generates. Its output is
compiled into the product, so it is a class T3 tool (Chapter 20), with its own tests and an entry
in the tool list. Figure [](#fig-ch22-regmap) is drawn from `hw/feb.toml` by the book's figure
pipeline, a third output of the same source.

```{.figure #fig-ch22-regmap src="book/figures/plots/ch22/regmap.py" caption="The front-end board's register map, drawn from the same specification as the header and the table: one row per register, bit 31 on the left, colored by access kind." alt="Twelve 32-bit register rows from 0x000 board_id to 0x040 threshold. Each row shows its fields as colored blocks, for example board_id with magic, board_type and slot, control with single bits for soft reset, trigger enable and bias enable, and error_flags with four single-bit rw1c flags. The access kind (ro, rw, rw1c) is written at the right." width="100%" inputs="hw/feb.toml"}
```

### Types that know their access

The generated header turns each register into a type and each field into a nested type:

```cpp
struct Control : Register<0x008, Access::rw, 0x00000000> {
  struct BiasEnable : Field<Control, 0, 1> {};
  struct TriggerEnable : Field<Control, 1, 1> {};
  struct SoftReset : Field<Control, 31, 1> {};
};
```

`Register` and `Field` carry the address, access, position and width as compile-time constants,
and compute masks from them:

```{.cpp include="minidaq/include/minidaq/hw/register.hpp" snippet="types"}
```

The accesses are templates constrained by the register's access:

```{.cpp include="minidaq/include/minidaq/hw/register.hpp" snippet="access"}
```

`write<feb::Status>(bus, 0)` does not compile, because `Status` is read only.
`write_field<feb::ErrorFlags::Overcurrent>(bus, 0)` does not compile, because a read-modify-write
of a write-1-to-clear register would clear every flag; `clear<feb::ErrorFlags>(bus, mask)` clears
flags. The test file proves these claims with `static_assert`s on concepts that ask whether a call
would compile, so loosening a constraint fails the build. Every access goes through
`RegisterBus`, the port of this chapter:

```{.cpp include="minidaq/include/minidaq/hw/register.hpp" snippet="bus"}
```

Both operations can fail and say so. An `MmioBus` fails on an address outside its region, an I2C
bus on a missing acknowledgment, a simulated board however a test tells it to. Nothing throws: a
register access often runs in a loop ten times a second for days, and its failures are expected
events, not exceptions.

### Testing a register layer

Three kinds of test cover the layer:

- The generated map is checked against its specification (addresses, accesses and reset values,
  by iterating the generated table).
- The field arithmetic is checked bit by bit, including a signed field: the temperature register
  holds a 16-bit two's complement number in 1/128 °C, and `0xF380` must decode to −25.0 °C.
- `MmioBus` is tested on real mapped memory. A `memfd` (an anonymous file in memory) stands in for
  a device's region, mapped by the same code, so the test checks that each access is one load or
  store at the right offset, and that an access outside the region or not aligned is refused. A
  `memfd` does not behave like a device, but it shows that the code touches the right addresses
  and nothing else.

## Slow-control buses and sensors

### What is on a detector board

Besides the data path, a detector board carries slow-control parts: temperature sensors near the
SiPMs and on the electronics, the bias supply (a DC-DC converter with a DAC for its setpoint and an
ADC that measures output and current), voltage monitors, perhaps a fan controller and an EEPROM
with the serial number and calibration. They talk over slow, cheap, simple buses:

- **I2C**: two wires, addressed devices, typically 100 or 400 kbit/s. Sensors, DACs, EEPROMs. A
  device that is absent or busy does not acknowledge its address, and the access fails
  immediately. Linux exposes a bus as `/dev/i2c-N`.
- **SPI**: four wires, a chip-select per device, several Mbit/s, no acknowledgment at all: a
  missing device returns whatever the data line floats to. ADCs, DACs, flash memories.
  `/dev/spidevB.C`.
- **UART**: a serial line to a microcontroller or a power supply with its own command language.
  `/dev/ttyS0`, `/dev/ttyUSB0`.
- **GPIO**: single pins: a power-good signal, an enable line, a reset. Linux's interface is the
  character device `/dev/gpiochipN` with the libgpiod library; the older sysfs interface
  (`/sys/class/gpio`) is deprecated.

On many boards the FPGA or a microcontroller owns these buses and presents the results as
registers, as MiniDAQ's simulated board does. Either way, some code turns a sensor's bits into a
temperature, and it must follow the datasheet, not memory.

### Reading a sensor from its datasheet

Take the Texas Instruments TMP117, a digital I2C temperature sensor that detector boards use for its
accuracy. Its datasheet says: the temperature result is register `0x00`, 16 bits, two's complement,
7.8125 m°C per bit (1/128 °C); the configuration is register `0x01`; the device ID register `0x0F`
reads `0x0117` in its low 12 bits. And, in a sentence easy to miss: after a reset, the temperature
register reads −256 °C (`0x8000`) until the first conversion completes. A slow control that
believes that number right after power-up sees a detector at −256 °C. If it compensates the bias for
it, it sets a bias 9.6 V too low (281 degrees at 34 mV per degree); if it clamps, the lowest bias it
allows. Exercise 22.3 decodes this sensor, and the decoder's first job is to recognize a reading
that is not a temperature.

The same holds for every sensor: check its identity before you trust it, know what it reads before
it has measured anything, and know the range it can physically report. MiniDAQ does not believe a
temperature below 5 °C. A scanner room is never that cold, so such a reading is a broken sensor, a
missing one, or a register never written.

## Keeping the gain constant

### The physics in one line

Chapter 8 introduced the SiPM: avalanche photodiodes biased above breakdown, whose gain is
proportional to the overvoltage, the bias minus the breakdown voltage. The breakdown voltage rises
with temperature. For the SiPM this book models, the Hamamatsu S14160-3050HS, the datasheet gives a
breakdown voltage of 38 V at 25 °C, a temperature coefficient of 34 mV/°C, a recommended operating
voltage 2.7 V above breakdown, and a gain of 2.5 × 10^6^ there. (Other SiPMs differ: onsemi's
J-Series, for example, breaks down near 24.5 V with 21.5 mV/°C. The law is the same; the numbers
are the board's.) At a fixed bias, one degree warmer takes 34 mV off a 2.7 V overvoltage: 1.3% of
gain per degree. The fix is to let the bias follow the temperature:

  V~bias~(T) = V~bd~(25 °C) + k · (T − 25 °C) + V~ov~

with k = 34 mV/°C and V~ov~ = 2.7 V. At 25 °C that is 40.7 V; at 30 °C, 40.87 V. Figure
[](#fig-ch22-gain) shows the difference.

```{.figure #fig-ch22-gain src="book/figures/plots/ch22/gain.py" caption="Gain against temperature, from the datasheet model. At a fixed bias the gain falls 1.3% per degree; with the bias following the temperature it stays at its nominal value, within the 5 mV dead band." alt="Line chart of gain in percent of nominal against SiPM temperature from 20 to 41 degrees. A dashed line for a fixed bias of 40.7 V falls from about 106 to 80 percent. A solid line for the compensated bias stays at 100 percent. Shaded bands mark the warning range from 35 degrees and the alarm from 40." width="70%"}
```

This assumes the sensor reads the SiPMs' temperature, which is only approximately true: a sensor on
the board lags the SiPMs and misses the gradient across them. The compensation removes most of the
drift; the energy calibration and the daily quality control remove the rest, and the hazard analysis
says how much is left (H-10 below).

### MiniDAQ's slow control

`SlowControl` runs a cycle every 100 ms on its own thread. For each board it:

1. reads the identity, the temperature, the status, the error flags, the measured bias and the
   bias current;
2. checks each against its limits;
3. computes the bias for the temperature and clamps it to fixed limits (36 to 43 V);
4. writes a new setpoint only if it moved by at least 5 mV, about 0.15 °C, so that a noisy sensor
   does not make the supply chatter.

The settings are a plain struct:

```{.cpp include="minidaq/include/minidaq/hw/slow_control.hpp" snippet="settings"}
```

The cycle for one board is the heart of the chapter, and short enough to read whole:

```{.cpp include="minidaq/src/hw/slow_control.cpp" snippet="step-board"}
```

Read it for its order:

- **Everything is read before anything is decided.** One failed read fails the board's whole
  cycle: deciding from half a cycle's readings acts on a temperature from one moment and a current
  from another.
- **A failed write fails the cycle too.** Only a cycle in which every access succeeded ends a run
  of failed cycles, and three in a row latch a fault. So a board that answers every read and
  refuses every write cannot sit unbiased forever with no fault to say why.
- **The identity is checked before any other register is believed**, and the temperature before
  it is used.
- **The board's own findings come first** (its overtemperature trip, overcurrent flag, supply
  fault), before the software's.
- **The supply is enabled last.** On a board just powered up or recovered, the ramp rate and the
  setpoint are written before the supply is enabled, so it never drives a stale setpoint.

### Warnings, alarms and hysteresis

Temperature has three levels. At 35 °C the board is in warning: the status says so, an operator can
act, and the acquisition goes on. The warning clears only below 34 °C. That degree of hysteresis
keeps a temperature hovering at 35.0 from flooding the operator with warnings. At 40 °C the board
is in alarm, which is a fault: the bias goes off and stays off. These numbers are this book's
(assumption: confirm with team). The shape is common to every slow control: a warning with
hysteresis, an alarm that latches, a reading that is not believed. Figure [](#fig-ch22-states)
draws the three levels and the latch of the next section.

```{.figure #fig-ch22-states src="book/figures/tikz/ch22/states.tex" caption="A board's temperature states: a warning with one degree of hysteresis, and an alarm that latches a fault until an operator resets it." alt="Three states: ok, warning and fault latched. Ok goes to warning at 35 degrees and back below 34. Warning goes to fault at 40 degrees. Fault returns to ok only through the operator's reset, which powers the board up again. A note lists other causes of a fault: board trip, overcurrent, supply fault, three failed cycles and a sensor reading below 5 degrees." width="75%"}
```

### Latching, and who clears a fault

A fault latches: the board stays in `fault`, bias off, until an operator acknowledges it, even if
the cause goes away. A self-clearing fault would make a board that overheats every few minutes
cycle its bias during a scan, and the run's data a mixture of good and bad periods nobody decided
to keep. An acknowledgment is a decision by a person who has seen the fault. In MiniDAQ it is the
`reset` command after a fault: it clears the board's sticky error flags and powers the board up
again. If the cause is still there, the fault latches again in the next cycle.

A test found a subtlety. `reset` acknowledges, and the service goes back to `idle` at once; the
slow control processes the acknowledgment in its next cycle, up to 100 ms later. In between, the
state that readers see still shows the old fault, and the service's monitor, which checks for
hardware faults every few milliseconds, moved the service straight back to `fault`. The fix is a
sequence number. Each acknowledgment increments a counter, each cycle publishes the counter it has
processed, and a fault from a cycle that has not seen the latest acknowledgment is not reported.

### Faults and the fail-safe state

`latch` is the only way into the fault state. It records why, records a `hw_fault` event with the
board and cause in Chapter 21's flight recorder, and switches the board's bias off. A SiPM's
fail-safe state is unbiased: it produces no data, which the run's integrity verdict reports, and
cannot be damaged by its own current. The switch-off is best effort. A board that does not answer
cannot be told anything, and then only its own protection is left. So the simulated board, like a
real one, switches its bias off by itself above 60 °C. Software is one layer of protection, not the
only one.

The causes, each with its test:

| Cause | Detected by | Why it matters |
|---|---|---|
| No answer | 3 cycles in a row with a failed access | The bias is no longer controlled |
| Wrong identity | `board_id` magic is not `0x4D51`; all ones means the device may have gone | Every other register is meaningless |
| Temperature | 40 °C or above, or below 5 °C | Gain far from calibration, or a broken sensor |
| Board overtemperature | The board's own trip flag | The hardware has already acted |
| Overcurrent | Flag, or more than 500 µA | A damaged SiPM, a short, or light in the gantry |
| Supply | The board says its supply cannot hold the setpoint | The overvoltage is wrong |
| Not reached | The bias has not reached the setpoint within the ramp time plus 2 s | A supply or a readback that is broken |

The last row is easiest to forget. A supply that ramps at 1 V/s needs 40.7 s from zero. A fixed
5 s timeout would fault every board at every power-up, and no check at all would wait forever for a
stuck supply. The deadline is computed from the distance and the rate when the board leaves the
ready state, plus a grace period.

::: box-mistakes
- Retrying a failed write until it succeeds, inside the cycle. A board that does not answer then
  holds the whole slow control, and every other board goes uncontrolled with it. Count failures
  across cycles instead, and give up on one board, not on all.
- A timeout without an action. "The supply did not answer" must lead somewhere: a fault, a bias
  off, a status an operator sees.
- A fault that clears itself. The data of a run with intermittent faults is a mixture nobody chose.
- Treating the software limit as the protection. The board's own limits, set in hardware or
  firmware, protect the detector when the software is gone.
- Computing the bias from a temperature that was never measured: the sensor's reset value, a zero
  from a register that failed to read, or the last good value from an hour ago.
:::

## Hardware in the service

### A port that lives longer than a run

Chapter 6 gave the acquisition service ports for its detector and sink, created for every run. The
hardware is different: the bias must be controlled from server start to stop, run or no run.
`HardwarePort` is given to the service once, with five operations: whether every board is ready,
the latched fault if any, acknowledge, the boards' state, and a description. The service uses it in
three places:

- `start` refuses with `device_error`, and the reason, while a board is not ready.
- The monitor thread checks for a hardware fault in every state but `fault`. During a run, the run
  stops with the fault source `hw`. Outside a run the service goes to `fault` at once, so an
  operator sees a board that failed overnight before the first patient.
- `reset` after a fault acknowledges it.

The status gains a `hardware` field with every board's state, temperature, setpoints, measured
bias, current and fault. The run record is the status at the end of the run, so every run records
its detectors' state (control API 2.2, a minor version, because the field is new and nothing else
changes).

The adapter, `SlowControlHardware`, builds the buses from a hardware description (a JSON file given
with `--hardware`, parsed as strictly as Chapter 6's acquisition configuration), starts the slow
control, and switches every bias off when the server shuts down. For simulated boards, the
description can make a board's temperature follow a file, so a system test or a demonstration warms
a detector by writing a number:

```json
{"schema_version": "1.0", "backend": "simulated", "period_ms": 20,
 "bias": {"ramp_v_per_s": 50.0},
 "boards": [{"slot": 0, "temperature_file": "/tmp/feb0-temperature.txt"}, {"slot": 1}]}
```

### Testing without hardware, at simulated time

`FakeBoard` is a board as a program: its eleven registers (those of map 1.0; Chapters 24 and 38 add
four) with their access rules, a supply that moves towards its setpoint at the programmed rate, the
board's own overtemperature trip, and three failure modes besides normal operation (unresponsive,
vanished, weak supply). Its time is a function its owner gives:

```{.cpp include="minidaq/src/hw/fake_board.cpp" snippet="fake-physics"}
```

In a unit test, time is a variable the test advances. A ramp from 0 to 40.7 V at 1 V/s takes 41
seconds of simulated time and no real time, so a test checks the ramp, the deadline and the moment
a fault latches, to the cycle and in microseconds. The tests read like the requirements. The slow
control:

- keeps the overvoltage constant as the temperature moves;
- never sets a bias outside its limits;
- writes the ramp rate and the setpoint before it enables the supply (checked by a bus that records
  the order of the writes);
- warns with hysteresis and switches the bias off at the alarm;
- latches a fault for each way a board fails;
- clears an acknowledged fault only when its cause has gone.

One test runs the real thread with the steady clock, to check that it starts and stops; every other
test calls `step()` with a time it chooses.

The service is tested with the real adapter and simulated boards, a temperature file and a 10 ms
period. A system test does the same with the shipped programs: a server with two simulated boards,
a run, a file rewritten to 41.5 °C, and then the checks an operator would make. The run stops with
`hw: board 0 (slot 0): temperature 41.50 C is at or above the alarm limit 40.0 C`. Board 0 is in
fault and board 1 still ready. The flight recorder holds the `hw_fault` event and the run's fault
with source `hardware`. A reset while the board is still hot does not hold. After it has cooled, a
reset, a new configuration and a run succeed, and the run record shows both boards ready with the
setpoints their temperatures ask for.

::: box-regulated
The slow control implements risk controls of a new hazard, H-10: detector gain drifts with
temperature. Its sequence is this chapter's opening scene; its harm is a quantitative value or an
artifact that contributes to a wrong diagnosis. The controls are the compensation (RC-26), the
faults that switch the bias off (RC-27), and a service that takes no data while a board is not
ready or has a fault and records each board's state with every run (RC-28). Each control traces to
requirements (SRS-HW-001 to SRS-HW-007) and each requirement to tests, with the tools of Part III.
The change went through change request CR-0008 with its impact analysis, and the design decision is
ADR 0017. The software now controls a high-voltage supply. Whether its limits and switch-off also
belong in the scanner's hardware safety concept under IEC 60601-1 is a system decision, recorded as
an assumption.
:::

## Timeouts, retries and the order of failure

Hardware fails in a few ways, each with its symptom and answer:

- **It does not answer.** I2C: no acknowledgment, at once. A microcontroller behind a UART: no
  reply, after your timeout. PCIe: all ones. Count failures over cycles and give up after a
  number that tolerates a glitch (MiniDAQ: 3 cycles, 300 ms) but not a dead board.
- **It answers wrongly.** An SPI device that is missing returns all zeros or all ones, never an
  error; a sensor returns its reset value; a register reads a value outside its field's range.
  Check identities and plausibility, not only error codes.
- **It answers late.** A slow bus, a busy microcontroller, a supply that ramps. Distinguish "late"
  from "never" with a deadline computed from what the hardware should take.
- **It answers, and does not do what it said.** A supply that reports its setpoint and does not
  reach it. Measure the effect (the bias monitor), not the command.

Retry only a transient failure of an idempotent operation. Writing a setpoint again is idempotent;
clearing a flag is not, if it was set again in between; a FIFO read that failed halfway may have
consumed a word. Bound every retry, in count and in time, and never retry inside a loop that also
serves other boards. And decide the fail-safe state before writing the code: off for a bias supply,
on for a cooling fan, "stop and report" for a data link. Each output's fail-safe state is a design
decision for the hazard analysis, not for a `catch` block.

::: box-askteam
1. Who owns the register map of each board, in which format, and how does a change reach the
   software? Is the software's copy generated, and is the map versioned with the firmware?
2. How does the acquisition PC reach the boards' registers: a kernel driver, UIO, VFIO, a
   microcontroller over a serial link, or registers inside the data stream?
3. Which SiPMs and which bias supplies does the scanner use, with which temperature coefficient,
   overvoltage and limits? Where does the temperature for compensation come from, and how far is
   the sensor from the SiPMs?
4. What does each board do by itself when it overheats or loses its controller, and at which
   thresholds? Is that verified as part of the hardware?
5. Which faults stop an acquisition, which only warn, and who may acknowledge a fault?
6. Is there a hardware-in-the-loop bench with real boards, and which tests run on it?
:::

## Exercises {.unnumbered}

**Exercise 22.1 (M): Generate a register map.** *Goal:* write a generator that checks a register map
in TOML and writes a C++ header of constants (address, mask and shift of every field). *Time:* 60
minutes. The starter, the acceptance tests and the hints are in `exercises/ch22/e1_regmap/`.

**Exercise 22.2 (M): A bias controller with limits and alarms.** *Goal:* write the decision of one
slow-control cycle for one board: the bias for the temperature, clamped to limits, a warning with
hysteresis, an alarm that latches until acknowledged, and a reading that is not believed. *Time:* 60
minutes. The starter, the acceptance tests and the hints are in `exercises/ch22/e2_bias_control/`.

**Exercise 22.3 (E): Decode a temperature sensor.** *Goal:* decode the temperature and the device ID
registers of a TMP117 as its datasheet describes them, and refuse the reading it gives before its
first conversion. *Time:* 30 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch22/e3_tmp117/`.

**Exercise 22.4 (H): Fail safe when a supply stops answering.** *Goal:* write the guard around a
bias supply with a command interface: bounded retries of idempotent commands only, a deadline for
reaching the setpoint, a fail-safe state that is entered once and left only by an acknowledgment,
and an honest report when even the switch-off cannot be confirmed. *Time:* 90 minutes. The starter,
the acceptance tests and the hints are in `exercises/ch22/e4_supply_guard/`.

## MiniDAQ milestone: the detectors stay at their gain {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ reaches front-end boards through typed registers generated from one
specification, over a memory-mapped bus or a simulated board; a slow control keeps every board's
overvoltage constant as its temperature changes and latches faults with the bias off; the service
takes no data while a board is not ready or has a fault, and every run records its detectors'
state.
**Start:** tag `ch21`. **End:** tag `ch22`.
:::

1. Write change request CR-0008 and ADR 0017 before the code; add hazard H-10 with RC-26 to
   RC-28, the requirements SRS-HW-001 to SRS-HW-010 (SRS version 11) and the software item `hw`.
2. Write `hw/feb.toml` and `tools/regmap_gen.py` with its tests; generate
   `minidaq/hw/feb_regs.hpp` and `docs/hw/feb-register-map.md`, and add the test `docs.regmap`
   and the tool list entry TL-25.
3. Add `minidaq/hw/register.hpp` with the compile-time checks of its access rules, `MmioBus` with
   its tests on a `memfd`, and `FakeBoard` with its tests.
4. Add `SlowControl` with its tests at simulated time, and the `hw_fault` event of the flight
   recorder.
5. Add `HardwarePort`, the hardware description and `SlowControlHardware`; make the service
   refuse a start, stop a run and acknowledge on reset; add the `hardware` status field (API 2.2)
   and `minidaq_server --hardware`.
6. Add the service tests with simulated boards and the system test `system.hardware`.
7. Add Exercises 22.1 to 22.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; the trace matrix shows every SRS-HW requirement tested; H-10 is closed in the risk file;
the system test stops a run on a hot board and recovers after an acknowledgment; every starter of
the chapter fails. Tag `ch22`.

## Summary {.unnumbered}

- Linux gives a program its hardware through device files, sysfs and `mmap`: a kernel driver for
  what must be shared, fast and safe; UIO or a PCI resource file for registers from user space;
  VFIO for DMA from user space behind the IOMMU.
- Access device registers with `volatile`, one load or store per access, never with plain pointers,
  atomics or `memcpy`. A missing barrier is an `#error`, not a no-op.
- A PCIe write is posted: a lost device loses it silently, and a read of a lost device returns all
  ones.
- A register map has one source, from which the C++ and the document are generated, and the
  compiler refuses an access the register does not allow.
- Read sensors from their datasheets; a reading that cannot be physical is a fault, not a
  temperature.
- A SiPM's bias follows its temperature to keep the gain constant: 34 mV/°C on 2.7 V of
  overvoltage is 1.3% of gain per degree.
- Warnings have hysteresis; alarms and faults latch, switch the bias off and wait for an operator.
  The board's own protection is the last layer.
- The service takes no data while a board is not ready or has a fault, and every run records its
  boards' state. Test it all with a simulated board at simulated time.

## Further reading {.unnumbered}

- J. Corbet, A. Rubini and G. Kroah-Hartman, *Linux Device Drivers*, 3rd edition, O'Reilly, 2005,
  free online at lwn.net/Kernel/LDD3/: chapter 9, communicating with hardware (I/O memory and
  barriers). The kernel has changed since; the principles have not.
- The Linux kernel documentation, docs.kernel.org: "The Userspace I/O HOWTO" (UIO), "VFIO -
  Virtual Function I/O", "Linux kernel memory barriers" and "Bus-Independent Device Accesses"
  (`readl`, `writel` and their relaxed forms).
- Arm Limited, *Arm Architecture Reference Manual for A-profile architecture*: memory types and
  attributes, and the `DMB` and `DSB` instructions.
- PCI-SIG, *PCI Express Base Specification*: the ordering rules for posted and non-posted
  transactions.
