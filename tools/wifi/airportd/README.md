# airportd — patch 0019 (IO8Log2 variadic family)

`airportd` on 27.2 crashes with `SIGILL`/exit 139 about every 10 seconds because `IO8Log2` (private) was fed
through the generic variadic path, so `%.1f` landed in an integer register and the following `%@` read a double
as an object. Patch [`0019`](../../patches/0019-io80211-log-variadic-format.patch) classifies the format slot
for `IO8Log2`, `IO8Log` and `ASL_LOG`.

## Usage

```sh
# apply to a clean a2x source checkout
tools/wifi/airportd/apply-0019.sh /path/to/a2x-source

# verify the rows are present and the routed airportd is alive
tools/wifi/airportd/verify-io8log2.sh /path/to/a2x-source
```

`apply-0019.sh` uses `git apply --3way` when the tree is a git checkout, otherwise `patch -p1`; it refuses to
apply twice.
