# Fuzz targets

One libFuzzer target per parser of untrusted bytes: `<name>_fuzz.cpp` builds `grim_fuzz_<name>`. Every build replays the
corpus and all regressions as ctest `fuzz_replay_<name>`; only the `linux-fuzz` preset (Clang, ASan, UBSan) searches for
new inputs.

| Path | Contents |
|---|---|
| `corpus/<name>.zip` | start inputs, unpacked into the build tree by CMake; `seed_*` files are written by hand |
| `regressions/<name>/` | inputs that once crashed. **Never delete one** |
| `dict/<name>.dict` | words of the format |

```bash
cmake --preset linux-fuzz && cmake --build --preset linux-fuzz -j 4
python3 tools/ci/fuzz.py --build build/linux-fuzz --seconds 60
```

**A crash:** the tool prints the input's path and a command that repeats it. Fix the bug, copy the input to
`regressions/<name>/` under a name that says what was wrong, and run the replay test.
`grim_fuzz_<name> -minimize_crash=1 -runs=100000 <input>` makes it smaller first.

**A new target:** write `<name>_fuzz.cpp` (copy a small one), add `grim_add_fuzz_target(<name> DEPS …)` to
`CMakeLists.txt`, and pack a few valid inputs into `corpus/<name>.zip`. Besides "does not crash", check properties: what
was read can be written and read again.

**The corpus** is updated with `tools/ci/fuzz.py --merge`, which keeps the smallest set of inputs with the same
coverage. Do that after a format changes too.
