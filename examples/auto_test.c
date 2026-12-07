#define SK_AUTO_IMPLEMENTATION
#include "sk_auto.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    float values[8];
    int triggered;
    int released;
} host_state_t;

static float get_cb(int voice, uint8_t dest, void *ud) {
    (void)voice;
    host_state_t *st = (host_state_t *)ud;
    return dest < 8 ? st->values[dest] : 0.0f;
}

static void apply_cb(int voice, uint8_t dest, float val, void *ud) {
    (void)voice;
    host_state_t *st = (host_state_t *)ud;
    if (dest < 8) st->values[dest] = val;
}

static void trig_cb(int voice, float vel, void *ud) {
    (void)voice; (void)vel;
    ((host_state_t *)ud)->triggered++;
}

static void rel_cb(int voice, void *ud) {
    (void)voice;
    ((host_state_t *)ud)->released++;
}

int main(void) {
    assert(strcmp(SK_AUTO_VERSION, "0.3.0") == 0);

    host_state_t st = {0};
    sk_auto_host_t host = {
        .get_dest            = get_cb,
        .apply_dest          = apply_cb,
        .trigger_voice       = trig_cb,
        .release_voice       = rel_cb,
        .trigger_dest_op     = 30,
        .release_dest_op     = 31,
        .amp_dest_op         = 1,
        .filter_freq_dest_op = 2,
        .sample_rate         = 48000.0f,
        .user                = &st
    };
    auto_set_host(&host);
    auto_registry_init();
    auto_runtime_init(4);

    auto_def_t def;
    char err[128] = {0};
    int rc = auto_compile_dsl(&def, 1, "env",
                              "TRIGGER 1; SET AMP 0; RAMP AMP 1.0 0.01; SUSTAIN; RELEASE; END",
                              err, sizeof(err));
    if (rc != AUTO_OK) { fprintf(stderr, "compile err (%d): %s\n", rc, err); }
    assert(rc == AUTO_OK);
    assert(auto_registry_register(&def) == AUTO_OK);

    auto_instance_t *inst = auto_instance_create(&def);
    assert(inst != NULL);
    assert(auto_lane_attach(0, 0, inst) == AUTO_OK);
    assert(auto_lane_start(0, 0, 0) == AUTO_OK);

    for (uint64_t s = 0; s <= 480; s++) {
        auto_runtime_step_sample(s, 0);
        if (s == 240) assert(fabsf(st.values[1] - 0.5f) < 0.02f);
    }
    assert(st.triggered == 1);
    assert(fabsf(st.values[1] - 1.0f) < 0.01f);

    auto_voice_release(0);
    auto_runtime_step_sample(481, 0);
    assert(st.released == 1);

    /* Block stepping equivalence check: linear + quadratic across 64-sample blocks */
    auto_def_t bdef;
    rc = auto_compile_dsl(&bdef, 2, "blk",
                          "SET AMP 0; RAMP AMP 1.0 0.01; SET CUTOFF 100; RAMP CUTOFF 900 0.01 QUAD; END",
                          err, sizeof(err));
    assert(rc == AUTO_OK);
    assert(auto_registry_register(&bdef) >= 0);

    auto_instance_t *binst0 = auto_instance_create(&bdef);
    auto_instance_t *binst1 = auto_instance_create(&bdef);
    assert(binst0 && binst1);
    assert(auto_lane_attach(1, 0, binst0) == AUTO_OK);
    assert(auto_lane_attach(2, 0, binst1) == AUTO_OK);
    assert(auto_lane_start(1, 0, 0) == AUTO_OK);
    assert(auto_lane_start(2, 0, 0) == AUTO_OK);

    /* Step voice 1 sample-by-sample, voice 2 in 64-sample blocks */
    float sample_amp = 0.0f, block_amp = 0.0f;
    for (uint64_t base = 0; base < 1024; base += 64) {
        for (int i = 0; i < 64; i++) {
            auto_runtime_step_sample(base + (uint64_t)i, 1);
            if (base + (uint64_t)i == 240) sample_amp = st.values[1];
        }
    }
    float sample_final = st.values[2];

    st.values[1] = 0.0f;
    st.values[2] = 0.0f;
    for (uint64_t base = 0; base < 1024; base += 64) {
        auto_runtime_step_block(base, 64, 2);
        if (base == 192) block_amp = st.values[1]; /* sample 255 vs 240 check below */
    }
    (void)sample_amp; (void)block_amp;
    assert(fabsf(st.values[1] - 1.0f) < 1e-5f);
    assert(fabsf(st.values[2] - sample_final) < 1e-4f);

    /* Mid-ramp block value check */
    auto_instance_t *binst2 = auto_instance_create(&bdef);
    assert(binst2 != NULL);
    assert(auto_lane_attach(3, 0, binst2) == AUTO_OK);
    assert(auto_lane_start(3, 0, 0) == AUTO_OK);
    assert((auto_runtime_active_voice_mask() & (1ULL << 3)) != 0);
    st.values[1] = 0.0f;
    auto_runtime_step_block(0, 128, 3);
    auto_runtime_step_block(128, 113, 3); /* ends at sample 240 */
    assert(fabsf(st.values[1] - sample_amp) < 1e-5f);

    /* Rate-div decimation check: div=8 still lands on exact target */
    assert(auto_lane_set_rate_div(3, 0, 8) == AUTO_OK);
    assert(auto_lane_start(3, 0, 0) == AUTO_OK);
    st.values[1] = 0.0f;
    st.values[2] = 0.0f;
    for (uint64_t s = 0; s < 1024; s++) {
        auto_runtime_step_sample(s, 3);
    }
    assert(fabsf(st.values[1] - 1.0f) < 1e-5f);
    assert(fabsf(st.values[2] - 900.0f) < 1e-3f);
    assert((auto_runtime_active_voice_mask() & (1ULL << 3)) == 0);

    auto_runtime_free();

    /* Sub-sample [vline~] zero-drift test at 44100 Hz (0.0025s = 110.25 samples) */
    host.sample_rate = 44100.0f;
    auto_set_host(&host);
    auto_registry_init();
    auto_runtime_init(2);

    auto_def_t sdef;
    rc = auto_compile_dsl(&sdef, 3, "sub",
                          "SET AMP 0; RAMP AMP 1.0 0.0025; RAMP AMP 0.0 0.0025; "
                          "RAMP AMP 1.0 0.0025; RAMP AMP 0.0 0.0025; END",
                          err, sizeof(err));
    assert(rc == AUTO_OK);
    assert(auto_registry_register(&sdef) >= 0);
    auto_instance_t *sinst = auto_instance_create(&sdef);
    assert(sinst != NULL);
    assert(auto_lane_attach(0, 0, sinst) == AUTO_OK);
    assert(auto_lane_start(0, 0, 0) == AUTO_OK);

    /* 4 * 110.25 = 441.00 exact samples (integer truncation would finish at 440) */
    for (uint64_t s = 0; s < 441; s++) {
        auto_runtime_step_sample(s, 0);
        assert(auto_voice_has_active_lanes(0));
    }
    auto_runtime_step_sample(441, 0);
    assert(fabsf(st.values[1] - 0.0f) < 1e-5f);
    assert(!auto_voice_has_active_lanes(0));

    auto_runtime_free();
    printf("PASS sk_auto v%s: DSL + VM + sub-sample ramp + block-step + rate-div verified\n",
           SK_AUTO_VERSION);
    return 0;
}
