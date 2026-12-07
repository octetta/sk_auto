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
    assert(strcmp(SK_AUTO_VERSION, "0.1.1") == 0);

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

    auto_runtime_free();
    printf("PASS sk_auto v%s: DSL + VM + ramp + sustain + release verified\n",
           SK_AUTO_VERSION);
    return 0;
}
