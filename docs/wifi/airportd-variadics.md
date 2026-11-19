# Stability: `IO8Log2` and airportd's exit 139

## Failure

`airportd` writes, for every background scan,

```
<%s[%d]> BACKGROUND SCAN SCHEDULED on interface %@ in %.1fs with SSID list %@, remaining SSID list %@\n
```

through the private `IO8Log2(uint32_t level, const char *format, ...)`. Because `IO8Log2` is private, the
variadic table (`src/interpreter/candidate/interp/vararg.c`) fed it through the generic arm-stack tail, which
moved every slot into the integer sequence: the `%.1f` slot landed in `r9` and the following `%@` read those 8
bytes as an object. Measured on r27 `cd14be8c`:

```
SIGSEGV fault 0x0 in __CFCopyFormattingDescription+0x1f
  <- __CFStringAppendFormatCore+0x3017 <- _logv <- IO8Log2
```

`airportd` died with `SIGILL`/exit 139 roughly every 10 seconds. A minimal native `IO8Log2` with a `0.0`
double (a NULL slot) survives; any other bit pattern crashes, which confirms the misclassification rather than
a broader CF failure.

## Fix

[`patches/0019-io80211-log-variadic-format.patch`](../../patches/0019-io80211-log-variadic-format.patch)
adds the variadic rows for the private IO80211 logging family:

```c
{"IO8Log2", 1}, {"IO8Log", 0}, {"ASL_LOG", 1},
```

The format is fixed argument 1 for `IO8Log2` and `ASL_LOG`, and argument 0 for `IO8Log`; all three take the
tail on the arm stack. The same file also shows the two sibling call sites `airportd` uses
(`IO8Log` at `+0x40290`, `ASL_LOG` at `+0x3ffb0`) for the "not entitled" warnings, so the patch covers the
whole family rather than only the background-scan line.

## Verification

1. Rebuild a2x with `0019`; route it as `airportd` (see the companion `evidence/wifi-a2x-20261118.md` for
   build/routing details).
2. `launchctl print gui/501/com.apple.airportd` (or the daemon's label) shows the process staying up; there
   should be no new `SIGILL`/exit 139 records in its stderr/crash logs.
3. `tools/wifi/airportd/verify-io8log2.sh` checks that the built source contains the three rows and that the
   routed daemon is alive.
