/* obs_wait_for_destroy_queue() during a video reset on another thread (#7715).
 *
 * The wait first asks whether the graphics thread runs. A reset joins that
 * thread and starts a new one, and wrote the answer under a lock that the
 * wait did not take: a data race, which ThreadSanitizer reports.
 *
 * waits_end_during_resets: threads wait again and again while the main thread
 * resets the video. Every wait must return: a graphics task that a
 * reset finds in the queue runs on the next graphics thread. */
#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <pthread.h>
#include <cmocka.h>
#include <obs.h>
#include <util/threading.h>

#define RESETS 15
/* One is asleep in its wait most of the time, and then reads nothing. */
#define WAITERS 6

static struct obs_video_info video_info(uint32_t size)
{
	struct obs_video_info ovi = {.graphics_module = GRAPHICS_MODULE_PATH,
				     .fps_num = 60,
				     .fps_den = 1,
				     .base_width = size,
				     .base_height = size,
				     .output_width = size,
				     .output_height = size,
				     .output_format = VIDEO_FORMAT_NV12,
				     .colorspace = VIDEO_CS_709,
				     .range = VIDEO_RANGE_PARTIAL,
				     .scale_type = OBS_SCALE_BICUBIC};
	return ovi;
}

static volatile bool resets_done;
static volatile long waits;

static void *wait_repeatedly(void *unused)
{
	(void)unused;
	while (!os_atomic_load_bool(&resets_done)) {
		obs_wait_for_destroy_queue();
		os_atomic_inc_long(&waits);
	}
	return NULL;
}

static void waits_end_during_resets(void **state)
{
	(void)state;
	struct obs_video_info first = video_info(32);
	assert_int_equal(obs_reset_video(&first), OBS_VIDEO_SUCCESS);

	pthread_t waiters[WAITERS];
	for (int i = 0; i < WAITERS; i++)
		assert_int_equal(pthread_create(&waiters[i], NULL, wait_repeatedly, NULL), 0);
	int failed = 0;
	for (uint32_t i = 0; i < RESETS; i++) {
		struct obs_video_info next = video_info(i % 2 ? 32 : 64);
		if (obs_reset_video(&next) != OBS_VIDEO_SUCCESS)
			failed++;
	}
	os_atomic_set_bool(&resets_done, true);
	for (int i = 0; i < WAITERS; i++)
		assert_int_equal(pthread_join(waiters[i], NULL), 0);

	assert_int_equal(failed, 0);
	assert_true(os_atomic_load_long(&waits) > 0);
}

static int setup(void **state)
{
	(void)state;
	return obs_startup("en-US", NULL, NULL) ? 0 : -1;
}

static int teardown(void **state)
{
	(void)state;
	obs_shutdown();
	return 0;
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(waits_end_during_resets, setup, teardown),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
