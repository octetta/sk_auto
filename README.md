# sk_auto

Single-header C11 sample-accurate automation / modulation lane VM & DSL (`v0.1.0`).

## What This Is

`sk_auto.h` is a zero-dependency single-header C11 library implementing:
- **Immutable compiled automation definitions** (`auto_def_t`): instructions (`SET`, `RAMP` linear/quadratic/exponential, `WAIT`, `SUSTAIN`, `TRIGGER`, `RELEASE`, `LOOP`, `END`), parameter declarations, and text DSL compiler (`auto_compile_dsl`) + decompiler.
- **Zero-allocation real-time runtime** (`auto_runtime_init`, `auto_runtime_step_sample`): multi-lane per-voice execution, sample-exact lock-free parameter update queue, and generation-checked instance handles.
- **Host-agnostic callbacks** (`sk_auto_host_t`): plug any parameter table, voice apply/get/gate functions, and sample rate via `auto_set_host`.

## Why I'd Use It

- **Sample-accurate envelopes, LFOs, and modulation sequences** without tying modulation logic to a single synth engine.
- **Audio-thread safe**: control thread compiles definitions and schedules parameter updates via a lock-free ring; audio thread only steps pre-allocated lanes.
- **Readable text DSL**: define complex multi-stage sweeps (`SET AMP 0; RAMP AMP 1.0 0.01; SUSTAIN; RAMP AMP 0.0 0.2; END`) and compile them at runtime.

## Where octetta Uses It

- **sk3** (`src/automation-def.{h,c}`, `src/automation-runtime.{h,c}`): drives multi-lane voice automation, ADSR/LFO presets, and sample-exact parameter ramps.

## Quick Example

```c
#define SK_AUTO_IMPLEMENTATION
#include "sk_auto.h"
#include <stdio.h>

static float my_amp = 0.0f;
static void apply_cb(int voice, uint8_t dest, float val, void *ud) {
    (void)voice; (void)ud;
    if (dest == 1) my_amp = val; /* AMP = 1 */
}

int main(void) {
    sk_auto_host_t host = { .apply_dest = apply_cb, .sample_rate = 48000.0f };
    auto_set_host(&host);
    auto_runtime_init(4);

    auto_def_t def;
    char err[128];
    auto_compile_dsl(&def, 1, "fade", "SET AMP 0; RAMP AMP 1.0 0.01; END", err, sizeof(err));

    auto_instance_t *inst = auto_instance_create(&def);
    auto_lane_attach(0, 0, inst);
    auto_lane_start(0, 0, 0);
    for (uint64_t s = 0; s <= 480; s++) auto_runtime_step_sample(s, 0);
    printf("amp=%.2f\n", my_amp);

    auto_runtime_free();
    return 0;
}
```

## Build & Test

```sh
make test
```

## License

MIT — see [LICENSE](LICENSE).
