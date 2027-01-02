/* One thread preloads frames for an async source while another shows the
 * preloaded frame (#7869, #8500), as the media thread and a restart of a media source
 * do. The frames change their size, so the preload frame is freed and made
 * again each time. Before, the other thread could be uploading it just then:
 * it read freed memory and crashed, or took the size of one frame and the
 * picture of the other. Each frame has one color, so a picture with two is
 * seen also when the freed memory can still be read.
 *
 * Needs the real graphics module: without one nothing is uploaded. */

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <string.h>
#include <cmocka.h>

#include "obs-internal.h"
#include "util/platform.h"
#include "util/threading.h"

#define SOURCE_ID "test_source_preload_show_race"
/* Both threads have a fixed number of turns: a loop that waits for the other
 * thread can keep it from running at all, for example under valgrind. */
#define PRELOADS 150
#define SHOWS 60

static const char *source_name(void *unused)
{
	(void)unused;
	return SOURCE_ID;
}

static void *source_create(obs_data_t *settings, obs_source_t *source)
{
	(void)settings;
	return source;
}

static void source_destroy(void *data)
{
	(void)data;
}

static struct obs_source_info source_info = {
	.id = SOURCE_ID,
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_ASYNC_VIDEO,
	.get_name = source_name,
	.create = source_create,
	.destroy = source_destroy,
};

static struct obs_source_frame *frames[2];
/* For the thread that shows: the other one writes the timestamps of `frames`. */
static struct obs_source_frame *own_frames[2];

static struct obs_source_frame *new_frame(int large, uint8_t color)
{
	struct obs_source_frame *frame =
		obs_source_frame_create(VIDEO_FORMAT_BGRA, large ? 1920 : 1280, large ? 1080 : 720);
	memset(frame->data[0], color, (size_t)frame->linesize[0] * frame->height);
	return frame;
}

static int setup(void **state)
{
	if (!obs_startup("en-US", NULL, NULL))
		return -1;
	struct obs_video_info video = {
		.graphics_module = GRAPHICS_MODULE_PATH,
		.fps_num = 30,
		.fps_den = 1,
		.base_width = 64,
		.base_height = 64,
		.output_width = 64,
		.output_height = 64,
		.output_format = VIDEO_FORMAT_NV12,
		.gpu_conversion = true,
		.colorspace = VIDEO_CS_709,
		.range = VIDEO_RANGE_PARTIAL,
		.scale_type = OBS_SCALE_BICUBIC,
	};
	if (obs_reset_video(&video) != OBS_VIDEO_SUCCESS)
		return -1;
	obs_register_source(&source_info);
	*state = obs_source_create_private(SOURCE_ID, "preload and show", NULL);
	for (int i = 0; i < 2; i++) {
		frames[i] = new_frame(i, (uint8_t)(0x20 + i));
		own_frames[i] = new_frame(i, (uint8_t)(0x40 + i));
	}
	return *state ? 0 : -1;
}

static int teardown(void **state)
{
	for (int i = 0; i < 2; i++) {
		obs_source_frame_destroy(frames[i]);
		obs_source_frame_destroy(own_frames[i]);
	}
	obs_source_release(*state);
	obs_wait_for_destroy_queue();
	obs_shutdown();
	return bnum_allocs() == 0 ? 0 : -1;
}

static void *preload(void *source)
{
	for (int i = 0; i < PRELOADS; i++) {
		frames[i % 2]->timestamp = (uint64_t)i;
		obs_source_preload_video(source, frames[i % 2]);
	}
	return NULL;
}

/* Whether the uploaded picture is one of the frames: its size, and one color.
 * Only the thread that shows changes it, so it stays as it is here. */
static bool one_frame(const struct obs_source *source)
{
	const uint32_t width = source->async_width, height = source->async_height;
	if (!(width == 1280 && height == 720) && !(width == 1920 && height == 1080))
		return false;

	bool same = false;
	obs_enter_graphics();
	gs_stagesurf_t *surface = gs_stagesurface_create(width, height, GS_BGRA);
	gs_stage_texture(surface, source->async_textures[0]);
	uint8_t *data;
	uint32_t linesize;
	if (gs_stagesurface_map(surface, &data, &linesize)) {
		same = true;
		/* every 8th row, its first and its last pixel */
		for (uint32_t y = 0; y < height; y += 8) {
			const uint8_t *row = data + (size_t)y * linesize;
			same = same && row[0] == data[0] && row[(width - 1) * 4] == data[0];
		}
		gs_stagesurface_unmap(surface);
	}
	gs_stagesurface_destroy(surface);
	obs_leave_graphics();
	return same;
}

static void run(obs_source_t *source, void (*show)(obs_source_t *source))
{
	pthread_t thread;
	int mixed = 0;

	obs_source_preload_video(source, frames[0]);
	assert_int_equal(pthread_create(&thread, NULL, preload, source), 0);
	for (int i = 0; i < SHOWS; i++) {
		show(source);
		mixed += !one_frame(source);
	}
	assert_int_equal(pthread_join(thread, NULL), 0);

	assert_int_equal(mixed, 0);
}

static void show_while_preloading(void **state)
{
	run(*state, obs_source_show_preloaded_video);
}

/* obs_source_set_video_frame() replaces the same frame and shows it. */
static void set_next_frame(obs_source_t *source)
{
	static int count;

	obs_source_set_video_frame(source, own_frames[count++ % 2]);
}

static void set_a_frame_while_preloading(void **state)
{
	run(*state, set_next_frame);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(show_while_preloading, setup, teardown),
		cmocka_unit_test_setup_teardown(set_a_frame_while_preloading, setup, teardown),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
