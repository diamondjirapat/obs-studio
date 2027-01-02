/* Original state of the core's graphics thread (#7715), renamed
 * oracle_obs_graphics_thread_state_*, over the oracle's own bmem and atomics.
 * The Tier 3 probe takes the same steps through it and through the Rust
 * entries and compares every answer. */
/* The MSVC UCRT headers define snprintf and friends inline in every object
 * that includes them, which lets a COFF link pull this member into an
 * unrelated test; keep them declarations only. */
#define _NO_CRT_STDIO_INLINE
#include "libobs/build/libobs.pch.h"

struct graphics_thread_state *oracle_obs_graphics_thread_state_create(void);
void oracle_obs_graphics_thread_state_destroy(struct graphics_thread_state *state);
bool oracle_obs_graphics_thread_state_starting(struct graphics_thread_state *state);
bool oracle_obs_graphics_thread_state_started(struct graphics_thread_state *state);
bool oracle_obs_graphics_thread_state_start_failed(struct graphics_thread_state *state);
bool oracle_obs_graphics_thread_state_stopping(struct graphics_thread_state *state);
bool oracle_obs_graphics_thread_state_stopped(struct graphics_thread_state *state);
bool oracle_obs_graphics_thread_state_exists(struct graphics_thread_state *state);

#define obs_graphics_thread_state_create oracle_obs_graphics_thread_state_create
#define obs_graphics_thread_state_destroy oracle_obs_graphics_thread_state_destroy
#define obs_graphics_thread_state_starting oracle_obs_graphics_thread_state_starting
#define obs_graphics_thread_state_started oracle_obs_graphics_thread_state_started
#define obs_graphics_thread_state_start_failed oracle_obs_graphics_thread_state_start_failed
#define obs_graphics_thread_state_stopping oracle_obs_graphics_thread_state_stopping
#define obs_graphics_thread_state_stopped oracle_obs_graphics_thread_state_stopped
#define obs_graphics_thread_state_exists oracle_obs_graphics_thread_state_exists
#include "graphics-thread-state.inc"
#undef obs_graphics_thread_state_create
#undef obs_graphics_thread_state_destroy
#undef obs_graphics_thread_state_starting
#undef obs_graphics_thread_state_started
#undef obs_graphics_thread_state_start_failed
#undef obs_graphics_thread_state_stopping
#undef obs_graphics_thread_state_stopped
#undef obs_graphics_thread_state_exists
