# Virtual Memory Simulation with LRU-Style Replacement

This project simulates **demand paging** for many processes that each run **binary searches** over a large logical array. Physical memory has a fixed number of frames. The simulator tracks **page faults**, **replacements** (when free memory is below a threshold), and classifies how a new frame was obtained.

---

## Build and run

Requires a normal C environment (Linux / WSL / similar).

```bash
make run
```

Builds `runsearch` from `LRU.c`, runs it, writes `output.txt` and `verboseoutput.txt`.

```bash
make db
```

Builds and runs `gensearch` to overwrite `search.txt` (defaults: 200 processes, 100 searches if no args).

```bash
make clean
```

Removes `runsearch`, `gensearch`, and generated outputs (per Makefile).