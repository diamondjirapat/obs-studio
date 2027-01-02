/* Whether the core's graphics thread runs (obs-video-init.c.h, #7715): the
 * `thread_initialized` flag obs_core_video held, which a video reset wrote
 * under the graphics task mutex and obs_wait_for_destroy_queue() read without
 * it. Each call is one atomic step, so any thread may ask at any time. NULL
 * has no thread and starts none. */

#include "libobs/build/libobs.pch.h"

enum graphics_thread_phase {
	GRAPHICS_THREAD_DOWN,
	GRAPHICS_THREAD_STARTING,
	GRAPHICS_THREAD_RUNNING,
	GRAPHICS_THREAD_STOPPING,
};

struct graphics_thread_state {
	volatile long phase;
};

static bool graphics_thread_step(struct graphics_thread_state *state, long from, long to)
{
	return state && os_atomic_compare_swap_long(&state->phase, from, to);
}

struct graphics_thread_state *obs_graphics_thread_state_create(void)
{
	return bzalloc(sizeof(struct graphics_thread_state));
}

void obs_graphics_thread_state_destroy(struct graphics_thread_state *state)
{
	bfree(state);
}

bool obs_graphics_thread_state_starting(struct graphics_thread_state *state)
{
	return graphics_thread_step(state, GRAPHICS_THREAD_DOWN, GRAPHICS_THREAD_STARTING);
}

bool obs_graphics_thread_state_started(struct graphics_thread_state *state)
{
	return graphics_thread_step(state, GRAPHICS_THREAD_STARTING, GRAPHICS_THREAD_RUNNING);
}

bool obs_graphics_thread_state_start_failed(struct graphics_thread_state *state)
{
	return graphics_thread_step(state, GRAPHICS_THREAD_STARTING, GRAPHICS_THREAD_DOWN);
}

bool obs_graphics_thread_state_stopping(struct graphics_thread_state *state)
{
	return graphics_thread_step(state, GRAPHICS_THREAD_RUNNING, GRAPHICS_THREAD_STOPPING);
}

bool obs_graphics_thread_state_stopped(struct graphics_thread_state *state)
{
	return graphics_thread_step(state, GRAPHICS_THREAD_STOPPING, GRAPHICS_THREAD_DOWN);
}

bool obs_graphics_thread_state_exists(struct graphics_thread_state *state)
{
	const long phase = state ? os_atomic_load_long(&state->phase) : GRAPHICS_THREAD_DOWN;
	return phase == GRAPHICS_THREAD_RUNNING || phase == GRAPHICS_THREAD_STOPPING;
}
