# Talking to hardware from Linux {#ch22}

::: box-why
The 8:00 quality control spectrum of a phantom has its photopeak at 511 keV; the 13:30 one, with a
lower count rate, at 485 keV: the cooling failed and the detector blocks warmed from 25 to
29 °C. At 34 mV per degree the SiPMs' breakdown rose by 136 mV and the overvoltage fell from 2.70 V to 2.56 V: 5% less gain. The DAQ sets every bias voltage through registers, so
MiniDAQ gets typed registers, a slow control whose bias follows the temperature, and a fail-safe
state.
:::

**Before you start.** Chapter 3 (threads, atomics and the memory model), Chapter 6 (ports and
adapters), Chapter 8 (SiPMs, energy resolution and the energy window), Chapter 9 (the readout link),
Chapter 15 (the hazard analysis) and Chapter 18 (test doubles). Reading: about 3.5 hours. Exercises:
6 to 8 hours. Milestone: 6 hours. If time is short, do Exercises 22.2 and 22.3 and leave 22.4 for
later.

## How Linux gives a program its hardware

### The intuition

A user-space program's addresses are virtual, and a device's registers are mapped nowhere until
somebody asks, in one of two ways (Chapter F4 has the system calls):

- A kernel driver owns the device, and the program uses `read`, `write` and `ioctl` on a device
  file, `/dev/something`. Safer and slower.
- The kernel maps the device's registers into the program's address space. Fast, and every mistake
  is yours.

A DAQ often uses both for one board: the data path through a DMA driver, the slow control through
mapped registers or a serial bus.

### The device model in five paths

Linux describes every device it knows in sysfs, a file system the kernel generates:

- `/sys/bus/pci/devices/` lists PCI devices by bus address (`0000:03:00.0`), with their IDs, bound
  driver, and one `mmap`-able file per memory region (`resource0`, `resource1`, ...).
- `/dev/` holds the device files drivers create: `/dev/i2c-1` for an I2C bus, `/dev/spidev0.0` for
  a SPI device, `/dev/ttyUSB0` for a serial port, `/dev/gpiochip0` for a GPIO controller,
  `/dev/uio0` for a device given to user space.
- `/sys/class/hwmon/` collects the sensors kernel drivers already read for you.

Which to use:

- **A kernel driver exists and does what you need** (a hwmon sensor, a network card, a USB-serial
  adapter): use it, with its locking, error handling and maintenance by others.
- **Registers only, no DMA, no fast interrupts**: map them from user space through the `resourceN`
  file in sysfs, or the UIO framework (`uio_pci_generic` for PCI, or a platform device on an
  embedded board), where a `read` of the 4-byte counter from `/dev/uioN` blocks until the next
  interrupt.
- **DMA from user space**: VFIO, which puts the device behind the IOMMU so a wrong descriptor
  address cannot overwrite the kernel's memory, as a device doing DMA through UIO can.
- **Fast and safe at once, and shared with other software**: a kernel driver, written with the
  firmware team and maintained as part of the product.

Figure [](#fig-ch22-paths) summarizes the four choices.

```{.figure #fig-ch22-paths src="book/figures/tikz/ch22/paths.tex" caption="Four ways from a user-space program to a device: a kernel driver's device file, a mapped PCI resource, UIO, and VFIO." alt="The acquisition service at the top reaches the detector board along four paths: a device file through a kernel driver, the sysfs resource file mapped for registers only, UIO with mapping and interrupts, and VFIO with DMA behind the IOMMU. All go through a bus box (PCIe, I2C, SPI, UART, GPIO) to the board. Notes contrast safe with fast." width="85%"}
```

::: box-regulated
A kernel driver runs with every privilege of the kernel, so a bug in it can corrupt any process,
including the one that writes the patient's data: Chapter 14's segregation argument no longer holds
for it. A user-space driver over UIO or VFIO keeps a defect inside one process. Keep kernel code
small, and prefer frameworks the kernel already maintains (assumption: confirm with team whether the
product ships its own kernel modules and how they are verified).
:::

### `mmap` and what it gives you

`mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, offset)` on a device file returns a
pointer through which loads and stores reach the device. The size is rounded to whole pages, the
offset is a multiple of the page size, and for UIO it selects the region (region N at N times the
page size). A PCI `resourceN` file is mapped uncached; `resourceN_wc` is write-combining, which
registers never are.

MiniDAQ's `MmioBus` opens the file with `O_SYNC`, which `/dev/mem` needs for an uncached mapping,
and checks size and offset before it maps:

```{.cpp include="minidaq/include/minidaq/hw/mmio_bus.hpp" snippet="mmio"}
```

None of this needs root: a udev rule gives the acquisition service's user access to exactly one
device (Chapter 25).

## Memory-mapped I/O

### Why every access is `volatile`

The compiler assumes memory is memory: a stored value stays until the program stores another. So it
may remove a load whose value is known, merge two stores to one address, and read a polled status
register once. For device registers all of that is false: reading `status` twice asks twice, writing
`1` then `0` to a reset bit is two commands, some reads advance a FIFO and some writes clear flags.
A plain pointer works in a debug build and fails at `-O2`.

`volatile` means "this access is observable behavior": the compiler emits every volatile access, in
order relative to other volatile accesses, with the size the type says. That is exactly what device
registers need, and all that `volatile` does:

```{.cpp include="minidaq/src/hw/mmio_bus.cpp" snippet="mmio-access"}
```

The value is read into a local `const std::uint32_t` before it goes into the `Expected`, whose
constructor takes a reference that cannot bind to a volatile object.

### Why not atomics

Chapter 3 said that `volatile` is not for threads; atomics are not for devices either. The C++
memory model lets a compiler merge two adjacent relaxed atomic stores or remove an atomic load,
because no thread could tell, but a device can. Use `volatile` for device memory and atomics for
memory shared between threads; for a register two threads access, `volatile` for the access and a
mutex for the threads.

### Barriers

The processor may still reorder volatile accesses. On x86-64, accesses to uncached memory happen in
program order, so a compiler barrier is enough. On AArch64 a store to a device may be reordered with
a store to normal memory: a DMA descriptor written to RAM, then a doorbell register, needs a `dmb`
(data memory barrier) between them. The kernel's `writel` includes such a barrier and
`writel_relaxed` does not; in user space you write it yourself:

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

The `#error` is deliberate: a barrier that silently does nothing on a new architecture passes every
test on the old one.

### Posted writes

A PCIe write is posted: the processor hands it to the bus and continues. A later read from the same
device cannot overtake it, so it confirms that the write arrived. Two consequences matter:

- Timing a write measures when the processor issued it, not when the board executed it.
- A write to a device that has gone (unplugged, powered off, dropped off the link) does not fail; it
  disappears, and the next read returns all ones, `0xFFFFFFFF`.

So MiniDAQ reads the board's identity register at the start of every cycle and treats all ones as
"the device may have gone".

::: box-mistakes
- Using `memcpy` on a block of registers, which guarantees neither the size, the number nor the
  order of the accesses.
- Reading a 32-bit register as two 16-bit halves, or a 64-bit counter as two words without a latch:
  the value can change in between.
- A read-modify-write of a write-1-to-clear register, which clears every flag that was set, handled
  or not.
:::

## Register maps from one specification

### The intuition

A board's register map is an interface between two teams, and it changes: a register added, a field
moved, a bit made write-1-to-clear. A hand-written copy drifts, so generate both sides from one
source: SystemRDL 2.0 (Accellera) or IP-XACT (IEEE 1685) if your firmware team uses one, or for a
few dozen registers a simpler format and a small generator, as in MiniDAQ.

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
- `rw1c`: flags the hardware sets and software clears by writing 1, so software clears exactly the
  flags it has handled.

The generator, `tools/regmap_gen.py`, checks the specification first: addresses aligned and
distinct, fields inside 32 bits and not overlapping, no reset bit outside the fields. It writes a
C++ header and a Markdown table (`docs/hw/feb-register-map.md`), and `docs.regmap` fails while
either differs from what the specification generates. Its output is compiled into the product, so it
is a class T3 tool (Chapter 20). Figure [](#fig-ch22-regmap) is a third output of the same source.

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
and compute masks from them; `get`, `get_signed`, `set` and `fits` follow in
`minidaq/include/minidaq/hw/register.hpp`:

```{.cpp include="minidaq/include/minidaq/hw/register.hpp" from="template <std::uint32_t Address, Access A" to="std::uint32_t mask = max << Lsb;"}
```

The accesses (`read`, `read_field`, `write`, `write_field`, `clear`) are templates constrained by
the register's access. The read-modify-write is the one only an `rw` register allows:

```{.cpp include="minidaq/include/minidaq/hw/register.hpp" from="// Read, change one field" to="=}"}
```

`write<feb::Status>(bus, 0)` does not compile, because `Status` is read only; nor does
`write_field<feb::ErrorFlags::Overcurrent>(bus, 0)`, because a read-modify-write of a
write-1-to-clear register would clear every flag; `clear<feb::ErrorFlags>(bus, mask)` clears flags.
The test file proves these claims with `static_assert`s on concepts that ask whether a call would
compile. Every access goes through `RegisterBus`, the port of this chapter:

```{.cpp include="minidaq/include/minidaq/hw/register.hpp" snippet="bus"}
```

Both operations can fail and say so, without throwing: an access that runs ten times a second for
days has expected failures, not exceptions.

### Testing a register layer

Three kinds of test cover the layer:

- The generated map is checked against its specification.
- The field arithmetic is checked bit by bit, including a signed field: the temperature register
  holds a 16-bit two's complement number in 1/128 °C, and `0xF380` must decode to −25.0 °C.
- `MmioBus` is tested on real mapped memory: a `memfd` (an anonymous file in memory) stands in for
  the region, so the test checks that each access is one load or store at the right offset, and that
  an access outside the region or not aligned is refused.

## Slow-control buses and sensors

### What is on a detector board

A detector board also carries slow-control parts: temperature sensors, the bias supply (a DC-DC
converter with a DAC for its setpoint and an ADC that measures output and current), voltage
monitors, perhaps a fan controller and an EEPROM with the serial number and calibration, on slow,
simple buses:

- **I2C**: two wires, addressed devices, typically 100 or 400 kbit/s. An absent or busy device does
  not acknowledge its address, and the access fails at once. `/dev/i2c-N`.
- **SPI**: four wires, a chip-select per device, several Mbit/s, no acknowledgment: a missing device
  returns whatever the data line floats to. `/dev/spidevB.C`.
- **UART**: a serial line to a microcontroller or a power supply with its own command language.
  `/dev/ttyS0`, `/dev/ttyUSB0`.
- **GPIO**: single pins (power-good, enable, reset), through `/dev/gpiochipN` and libgpiod; the
  sysfs interface (`/sys/class/gpio`) is deprecated.

On many boards an FPGA or a microcontroller owns these buses and presents the results as registers,
as MiniDAQ's simulated board does.

### Reading a sensor from its datasheet

Take the Texas Instruments TMP117, an accurate digital I2C temperature sensor. Its datasheet says:
the result is register `0x00`, 16 bits, two's complement, 7.8125 m°C per bit (1/128 °C);
configuration is register `0x01`; the device ID register `0x0F` reads `0x0117` in its low 12 bits.
And, easy to miss: after a reset, the temperature reads −256 °C (`0x8000`) until the first
conversion completes. A slow control that compensates for it sets a bias 9.6 V too low (281 degrees
at 34 mV per degree), or, if it clamps, the lowest bias it allows. Exercise 22.3 decodes this
sensor.

For every sensor, check its identity, know what it reads before it has measured, and know its
physical range. MiniDAQ does not believe a temperature below 5 °C: that is a broken or missing
sensor, or a register never written.

## Keeping the gain constant

### The physics in one line

A SiPM's gain is proportional to the overvoltage, the bias minus the breakdown voltage (Chapter 8),
which rises with temperature. For the book's Hamamatsu S14160-3050HS the datasheet gives a breakdown
of 38 V at 25 °C, 34 mV/°C, a recommended overvoltage of 2.7 V and a gain of 2.5 × 10^6^ there
(onsemi's J-Series: near 24.5 V and 21.5 mV/°C). At a fixed bias, one degree warmer takes 34 mV off
2.7 V: 1.3% of gain per degree. So the bias follows the temperature:

  V~bias~(T) = V~bd~(25 °C) + k · (T − 25 °C) + V~ov~

with k = 34 mV/°C and V~ov~ = 2.7 V. At 25 °C that is 40.7 V; at 30 °C, 40.87 V.
Figure [](#fig-ch22-gain) shows the difference.

```{.figure #fig-ch22-gain src="book/figures/plots/ch22/gain.py" caption="Gain against temperature, from the datasheet model. At a fixed bias the gain falls 1.3% per degree; with the bias following the temperature it stays at its nominal value, within the 5 mV dead band." alt="Line chart of gain in percent of nominal against SiPM temperature from 20 to 41 degrees. A dashed line for a fixed bias of 40.7 V falls from about 106 to 80 percent. A solid line for the compensated bias stays at 100 percent. Shaded bands mark the warning range from 35 degrees and the alarm from 40." width="70%"}
```

A board sensor lags the SiPMs and misses the gradient across them; the energy calibration and the
daily quality control remove what compensation leaves (H-10 below).

### MiniDAQ's slow control

`SlowControl` runs a cycle every 100 ms on its own thread. For each board it:

1. reads the identity, the temperature, the status, the error flags, the measured bias and the
   bias current;
2. checks each against its limits;
3. computes the bias for the temperature and clamps it to fixed limits (36 to 43 V);
4. writes a new setpoint only if it moved by at least 5 mV, about 0.15 °C, so a noisy sensor does
   not make the supply chatter.

The settings are a plain struct, `SlowControlSettings` in
`minidaq/include/minidaq/hw/slow_control.hpp`; its first fields are the limits:

```{.cpp include="minidaq/include/minidaq/hw/slow_control.hpp" from="struct SlowControlSettings {" to="int max_failed_cycles"}
```

The cycle for one board is `SlowControl::step_board`; the whole function, about 240 lines, is in
`minidaq/src/hw/slow_control.cpp`. It begins by reading every register:

```{.cpp include="minidaq/src/hw/slow_control.cpp" from="// Read everything first." to="=}"}
```

It ends by writing the bias, and enables the supply only on the board's first cycle, after the ramp
rate and the setpoint:

```{.cpp include="minidaq/src/hw/slow_control.cpp" from="if (!b.configured) {" to="=}"}
```

- **Everything is read before anything is decided.** One failed read fails the board's whole cycle,
  rather than acting on readings from two moments.
- **A failed write fails the cycle too.** Three failed cycles in a row latch a fault, so a board
  that refuses every write cannot sit unbiased forever.
- **The identity is checked before any other register is believed**, and the temperature before
  it is used.
- **The board's own findings come first** (overtemperature trip, overcurrent flag, supply fault).
- **The supply is enabled last**, after the ramp rate and setpoint, so it never drives a stale
  setpoint.

### Warnings, alarms and hysteresis

At 35 °C the board is in warning and the acquisition goes on; the warning clears only below 34 °C,
so a temperature hovering at 35.0 does not flood the operator. At 40 °C the board is in alarm, a
fault: the bias goes off and stays off. The numbers are this book's (assumption: confirm with team);
the shape is common to every slow control. Figure [](#fig-ch22-states) draws the three levels and
the latch.

```{.figure #fig-ch22-states src="book/figures/tikz/ch22/states.tex" caption="A board's temperature states: a warning with one degree of hysteresis, and an alarm that latches a fault until an operator resets it." alt="Three states: ok, warning and fault latched. Ok goes to warning at 35 degrees and back below 34. Warning goes to fault at 40 degrees. Fault returns to ok only through the operator's reset, which powers the board up again. A note lists other causes of a fault: board trip, overcurrent, supply fault, three failed cycles and a sensor reading below 5 degrees." width="75%"}
```

### Latching, and who clears a fault

A fault latches: the board stays in `fault`, bias off, until an operator acknowledges it, even if
the cause goes away; a self-clearing fault would cycle an overheating board's bias during a scan. In
MiniDAQ the acknowledgment is the `reset` command, which clears the board's sticky error flags and
powers it up again, to latch again if the cause remains.

A test found a subtlety: after `reset` the service returns to `idle` at once, the slow control
processes the acknowledgment up to 100 ms later, and meanwhile the monitor saw the old fault and
moved back to `fault`. The fix is a sequence number: each cycle publishes the acknowledgment count
it has processed, and a fault from a cycle that has not seen the latest acknowledgment is not
reported.

### Faults and the fail-safe state

`latch` is the only way into the fault state: it records why, records a `hw_fault` event in Chapter
21's flight recorder, and switches the bias off. A SiPM's fail-safe state is unbiased: no data,
which the integrity verdict reports, and no damage from its own current. A board that does not
answer cannot be told anything, so the simulated board, like a real one, switches its bias off by
itself above 60 °C: software is one layer of protection.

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

The last row is easiest to forget. A supply ramping at 1 V/s needs 40.7 s from zero, so a fixed 5 s
timeout would fault every board at power-up, and no check would wait forever for a stuck supply. The
deadline is the distance over the rate, plus a grace period.

::: box-mistakes
- A timeout without an action. "The supply did not answer" must lead to a fault, a bias off, a
  status an operator sees.
- Computing the bias from the last good temperature of an hour ago, or a zero from a register that
  failed to read.
:::

## Hardware in the service

### A port that lives longer than a run

Chapter 6's detector and sink ports are created for every run, but the bias must be controlled from
server start to stop. `HardwarePort` is given to the service once, with five operations: whether
every board is ready, the latched fault, acknowledge, the boards' state, and a description. The
service uses it in three places:

- `start` refuses with `device_error`, and the reason, while a board is not ready.
- The monitor thread checks for a hardware fault in every state but `fault`. During a run, the run
  stops with the fault source `hw`; outside a run the service goes to `fault` at once, so an
  operator sees a board that failed overnight before the first patient.
- `reset` after a fault acknowledges it.

The status gains a `hardware` field with every board's state, temperature, setpoints, measured bias,
current and fault, so every run record holds its detectors' state (control API 2.2).

The adapter, `SlowControlHardware`, builds the buses from a hardware description (a JSON file given
with `--hardware`, parsed as strictly as Chapter 6's configuration), starts the slow control, and
switches every bias off at shutdown. A simulated board's temperature can follow a file, so a test
warms a detector by writing a number:

```json
{"schema_version": "1.0", "backend": "simulated", "period_ms": 20,
 "bias": {"ramp_v_per_s": 50.0},
 "boards": [{"slot": 0, "temperature_file": "/tmp/feb0-temperature.txt"}, {"slot": 1}]}
```

### Testing without hardware, at simulated time

`FakeBoard` is a board as a program: its eleven registers (those of map 1.0; Chapters 24 and 38 add
four) with their access rules, a supply that moves towards its setpoint at the programmed rate, the
overtemperature trip, and three failure modes (unresponsive, vanished, weak supply). Its time is a
function its owner gives, and `FakeBoard::update_locked` in `minidaq/src/hw/fake_board.cpp` moves
the board to that time. The supply's part of it:

```{.cpp include="minidaq/src/hw/fake_board.cpp" from="// The supply moves at the programmed rate" to="=}"}
```

In a unit test, time is a variable the test advances (Chapter 18's seams): a ramp from 0 to 40.7 V
at 1 V/s takes 41 seconds of simulated time and no real time. The tests read like the requirements.
The slow control:

- keeps the overvoltage constant as the temperature moves;
- never sets a bias outside its limits;
- writes the ramp rate and the setpoint before it enables the supply (checked by a bus that records
  the order of the writes);
- warns with hysteresis and switches the bias off at the alarm;
- latches a fault for each way a board fails;
- clears an acknowledged fault only when its cause has gone.

One test runs the real thread with the steady clock; every other test calls `step()` with a time it
chooses.

The service is tested with the real adapter, simulated boards, a temperature file and a 10 ms
period, and a system test does the same with the shipped programs: two boards, a run, a file
rewritten to 41.5 °C. The run stops with
`hw: board 0 (slot 0): temperature 41.50 C is at or above the alarm limit 40.0 C`, board 1 stays ready, the flight recorder holds the `hw_fault` event, and a
reset holds only after the board cools.

::: box-regulated
The slow control implements risk controls of a new hazard, H-10: detector gain drifts with
temperature, the sequence of this chapter's opening, with a quantitative value or an artifact that
contributes to a wrong diagnosis as its harm. The controls are the compensation (RC-26), the faults
that switch the bias off (RC-27), and a service that takes no data while a board is not ready and
records each board's state with every run (RC-28), traced to SRS-HW-001 to SRS-HW-007. The change
went through CR-0008 with its impact analysis (ADR 0017). Whether the high-voltage limits also
belong in the scanner's hardware safety concept under IEC 60601-1 is a system decision, recorded as
an assumption.
:::

## Timeouts, retries and the order of failure

Hardware fails in a few ways, each with its symptom and answer:

- **It does not answer.** I2C: no acknowledgment, at once; a microcontroller behind a UART: no reply
  by your timeout; PCIe: all ones. Count failures over cycles and give up after a number that
  tolerates a glitch (MiniDAQ: 3 cycles, 300 ms) but not a dead board.
- **It answers wrongly.** A missing SPI device returns all zeros or all ones; a sensor returns its
  reset value; a register reads outside its field's range. Check identities and plausibility, not
  only error codes.
- **It answers late.** Distinguish "late" from "never" with a deadline computed from what the
  hardware should take.
- **It answers, and does not do what it said.** Measure the effect (the bias monitor), not the
  command.

Retry only a transient failure of an idempotent operation: writing a setpoint again is idempotent,
clearing a flag that was set again in between is not. Bound every retry, in count and in time, and
never retry inside a loop that serves other boards. Decide the fail-safe state before writing the
code: off for a bias supply, on for a cooling fan, "stop and report" for a data link. That is a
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
minutes. Files: `exercises/ch22/e1_regmap/`.

**Exercise 22.2 (M): A bias controller with limits and alarms.** *Goal:* write the decision of one
slow-control cycle for one board: the bias for the temperature, clamped to limits, a warning with
hysteresis, an alarm that latches until acknowledged, and a reading that is not believed. *Time:* 60
minutes. Files: `exercises/ch22/e2_bias_control/`.

**Exercise 22.3 (E): Decode a temperature sensor.** *Goal:* decode the temperature and the device ID
registers of a TMP117 as its datasheet describes them, and refuse the reading it gives before its
first conversion. *Time:* 30 minutes. Files:
`exercises/ch22/e3_tmp117/`.

**Exercise 22.4 (H): Fail safe when a supply stops answering.** *Goal:* write the guard around a
bias supply with a command interface: bounded retries of idempotent commands only, a deadline for
reaching the setpoint, a fail-safe state that is entered once and left only by an acknowledgment,
and an honest report when even the switch-off cannot be confirmed. *Time:* 90 minutes. Files: `exercises/ch22/e4_supply_guard/`.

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

- A kernel driver for what must be shared, fast and safe; UIO or a PCI resource file for registers
  from user space; VFIO for DMA behind the IOMMU.
- Access device registers with `volatile`, one load or store per access; a PCIe write is posted,
  and a read of a lost device returns all ones.
- A register map has one source, from which the C++ and the document are generated, and the
  compiler refuses an access the register does not allow.
- A SiPM's bias follows its temperature: 34 mV/°C on 2.7 V of overvoltage is 1.3% of gain per
  degree. A reading that cannot be physical is a fault.
- Warnings have hysteresis; faults latch, switch the bias off and wait for an operator, and the
  service takes no data meanwhile.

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
