/* When the RTMP output drops video frames (obs-rust/obs-studio#8166): with
 * dynamic bitrate only once more than 5 s are queued, as a last resort, and
 * without it at the thresholds of the settings. After a drop each video track
 * waits for a keyframe of its own.
 *
 * The test builds the real rtmp-stream.c into this executable and fills its
 * queue; nothing is sent. The output, encoder and service are small fakes, as
 * in test_rtmp_numbers.c. Time is the packets' own, so no case waits. */

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <cmocka.h>

/* Route the libobs calls the dynamic bitrate code makes to the fakes below.
 * The rest of rtmp-stream.c links against libobs as usual. */
#define obs_output_get_name fake_output_get_name
#define obs_output_get_delay fake_output_get_delay
#define obs_output_get_settings fake_output_get_settings
#define obs_output_get_video_encoder2 fake_output_get_video_encoder2
#define obs_output_get_audio_encoder fake_output_get_audio_encoder
#define obs_output_get_service fake_output_get_service
#define obs_encoder_get_name fake_encoder_get_name
#define obs_encoder_get_codec fake_encoder_get_codec
#define obs_encoder_update fake_encoder_update
#define obs_encoder_get_settings fake_encoder_get_settings
#define obs_encoder_get_caps fake_encoder_get_caps
#define obs_service_get_connect_info fake_service_get_connect_info

#include "rtmp-stream.c"

const char *obs_module_text(const char *lookup)
{
	return lookup;
}

/* ------------------------------------------------------------------------- */
/* fakes */

struct fake_encoder {
	obs_data_t *settings;
};

static struct fake_encoder video_encoder;
static obs_data_t *output_settings;
static int fake_output;  /* only its address is used */
static int fake_service; /* only its address is used */

#define FAKE_OUTPUT ((obs_output_t *)&fake_output)
#define FAKE_ENCODER ((obs_encoder_t *)&video_encoder)

const char *fake_output_get_name(const obs_output_t *output)
{
	(void)output;
	return "dbr test";
}

uint32_t fake_output_get_delay(const obs_output_t *output)
{
	(void)output;
	return 0;
}

obs_data_t *fake_output_get_settings(const obs_output_t *output)
{
	(void)output;
	obs_data_addref(output_settings);
	return output_settings;
}

obs_encoder_t *fake_output_get_video_encoder2(const obs_output_t *output, size_t idx)
{
	(void)output;
	return idx == 0 ? FAKE_ENCODER : NULL;
}

obs_encoder_t *fake_output_get_audio_encoder(const obs_output_t *output, size_t idx)
{
	(void)output;
	(void)idx;
	return NULL;
}

obs_service_t *fake_output_get_service(const obs_output_t *output)
{
	(void)output;
	return (obs_service_t *)&fake_service;
}

const char *fake_service_get_connect_info(const obs_service_t *service, uint32_t type)
{
	(void)service;
	return type == OBS_SERVICE_CONNECT_INFO_SERVER_URL ? "rtmp://127.0.0.1/live" : "key";
}

const char *fake_encoder_get_name(const obs_encoder_t *encoder)
{
	(void)encoder;
	return "video encoder";
}

const char *fake_encoder_get_codec(const obs_encoder_t *encoder)
{
	(void)encoder;
	return "h264";
}

uint32_t fake_encoder_get_caps(const obs_encoder_t *encoder)
{
	(void)encoder;
	return OBS_ENCODER_CAP_DYN_BITRATE;
}

/* Like libobs: the new values are merged into the encoder's settings. */
void fake_encoder_update(obs_encoder_t *encoder, obs_data_t *settings)
{
	struct fake_encoder *enc = (struct fake_encoder *)encoder;
	if (settings != enc->settings)
		obs_data_apply(enc->settings, settings);
}

obs_data_t *fake_encoder_get_settings(const obs_encoder_t *encoder)
{
	const struct fake_encoder *enc = (const struct fake_encoder *)encoder;
	obs_data_addref(enc->settings);
	return enc->settings;
}

/* ------------------------------------------------------------------------- */
/* helpers */

/* One video frame each 100 ms. */
#define STEP 100

static struct rtmp_stream *start_stream(bool dynamic_bitrate, int pframe_threshold_ms)
{
	video_encoder.settings = obs_data_create();
	obs_data_set_int(video_encoder.settings, "bitrate", 6000);

	output_settings = obs_data_create();
	obs_data_set_bool(output_settings, OPT_DYN_BITRATE, dynamic_bitrate);
	obs_data_set_int(output_settings, OPT_DROP_THRESHOLD, 700);
	obs_data_set_int(output_settings, OPT_PFRAME_DROP_THRESHOLD, pframe_threshold_ms);

	struct rtmp_stream *stream = bzalloc(sizeof(*stream));
	stream->output = FAKE_OUTPUT;
	assert_int_equal(pthread_mutex_init(&stream->packets_mutex, NULL), 0);
	assert_int_equal(pthread_mutex_init(&stream->dbr_mutex, NULL), 0);
	assert_int_equal(os_event_init(&stream->stop_event, OS_EVENT_TYPE_MANUAL), 0);

	assert_true(init_connect(stream));
	assert_true(stream->dbr_enabled == dynamic_bitrate);
	return stream;
}

static void end_stream(struct rtmp_stream *stream)
{
	free_packets(stream);
	deque_free(&stream->packets);
	deque_free(&stream->dbr_frames);
	da_free(stream->dbr_interpolation_table);
	dstr_free(&stream->path);
	dstr_free(&stream->key);
	dstr_free(&stream->username);
	dstr_free(&stream->password);
	dstr_free(&stream->bind_ip);
	os_event_destroy(stream->stop_event);
	pthread_mutex_destroy(&stream->dbr_mutex);
	pthread_mutex_destroy(&stream->packets_mutex);
	bfree(stream);

	obs_data_release(output_settings);
	obs_data_release(video_encoder.settings);
	output_settings = NULL;
	video_encoder.settings = NULL;
}

static struct encoder_packet new_packet(enum obs_encoder_type type, int ms)
{
	/* A packet's data has its reference count in front, as libobs
	 * allocates it. */
	long *refs = bzalloc(sizeof(long) + 1);
	*refs = 1;
	return (struct encoder_packet){
		.data = (uint8_t *)(refs + 1),
		.size = 1,
		.type = type,
		.dts_usec = (int64_t)ms * 1000,
	};
}

/* What rtmp_stream_data() does with a video packet. True if it was queued. */
static bool video(struct rtmp_stream *stream, size_t track, int ms, int priority)
{
	struct encoder_packet packet = new_packet(OBS_ENCODER_VIDEO, ms);
	packet.track_idx = track;
	packet.priority = packet.drop_priority = priority;
	packet.keyframe = priority == OBS_NAL_PRIORITY_HIGHEST;
	const bool queued = add_video_packet(stream, &packet);
	if (!queued)
		obs_encoder_packet_release(&packet);
	return queued;
}

static bool keyframe(struct rtmp_stream *stream, size_t track, int ms)
{
	return video(stream, track, ms, OBS_NAL_PRIORITY_HIGHEST);
}

static bool pframe(struct rtmp_stream *stream, size_t track, int ms)
{
	return video(stream, track, ms, OBS_NAL_PRIORITY_HIGH);
}

static void audio(struct rtmp_stream *stream, int ms)
{
	struct encoder_packet packet = new_packet(OBS_ENCODER_AUDIO, ms);
	assert_true(add_packet(stream, &packet));
}

/* A keyframe at 0, then P-frames up to and including `last` ms. */
static void fill(struct rtmp_stream *stream, int last)
{
	keyframe(stream, 0, 0);
	for (int ms = STEP; ms <= last; ms += STEP)
		pframe(stream, 0, ms);
}

struct queued {
	int audio;
	int keyframes;
	int others;
	bool in_order;
};

static struct queued look(struct rtmp_stream *stream)
{
	struct queued queued = {.in_order = true};
	int64_t last = 0;
	for (size_t i = 0; i < num_buffered_packets(stream); i++) {
		const struct encoder_packet *packet = deque_data(&stream->packets, i * sizeof(*packet));
		if (packet->type == OBS_ENCODER_AUDIO)
			queued.audio++;
		else if (packet->keyframe)
			queued.keyframes++;
		else
			queued.others++;
		queued.in_order = queued.in_order && packet->dts_usec >= last;
		last = packet->dts_usec;
	}
	return queued;
}

static long encoder_bitrate(void)
{
	return (long)obs_data_get_int(video_encoder.settings, "bitrate");
}

/* ------------------------------------------------------------------------- */
/* cases */

/* A dip is handled by the bitrate alone. */
static void up_to_five_seconds_only_the_bitrate_changes(void **state)
{
	(void)state;
	struct rtmp_stream *stream = start_stream(true, 900);
	stream->dbr_est_bitrate = 500;
	fill(stream, 5100);
	assert_int_equal(rtmp_stream_dropped_frames(stream), 0);
	assert_int_equal(look(stream).others, 51);
	assert_int_equal(encoder_bitrate(), 500);
	/* exactly 5 s are queued when this one is checked */
	assert_true(pframe(stream, 0, 5200));
	assert_int_equal(rtmp_stream_dropped_frames(stream), 0);
	end_stream(stream);
}

static void over_five_seconds_audio_and_keyframes_stay(void **state)
{
	(void)state;
	struct rtmp_stream *stream = start_stream(true, 900);
	stream->dbr_est_bitrate = 500;
	for (int ms = 0; ms <= 5300; ms += STEP) {
		if (ms % 2000 == 0)
			assert_true(keyframe(stream, 0, ms));
		else
			pframe(stream, 0, ms);
		audio(stream, ms);
	}
	const struct queued queued = look(stream);
	assert_int_equal(queued.others, 0);
	assert_int_equal(queued.keyframes, 3); /* 0, 2000, 4000 */
	assert_int_equal(queued.audio, 54);
	assert_true(queued.in_order);
	/* every P-frame, with the one that came last */
	assert_int_equal(rtmp_stream_dropped_frames(stream), 54 - 3);
	end_stream(stream);
}

static void after_a_drop_the_video_waits_for_a_keyframe(void **state)
{
	(void)state;
	struct rtmp_stream *stream = start_stream(true, 900);
	fill(stream, 5200);
	assert_false(pframe(stream, 0, 5300));
	assert_false(pframe(stream, 0, 5400));
	assert_true(rtmp_stream_congestion(stream) == 1.0f);
	assert_true(keyframe(stream, 0, 5500));
	assert_true(pframe(stream, 0, 5600));
	assert_int_equal(rtmp_stream_dropped_frames(stream), 52 + 2);
	assert_true(rtmp_stream_congestion(stream) < 1.0f);
	end_stream(stream);
}

static void a_longer_threshold_of_the_user_is_kept(void **state)
{
	(void)state;
	struct rtmp_stream *stream = start_stream(true, 10000);
	fill(stream, 10200);
	assert_int_equal(rtmp_stream_dropped_frames(stream), 0);
	assert_false(pframe(stream, 0, 10300));
	assert_int_equal(rtmp_stream_dropped_frames(stream), 103);
	end_stream(stream);
}

/* Control: 700 ms for B-frames and 900 ms for P-frames, as before. */
static void without_dynamic_bitrate_nothing_changes(void **state)
{
	(void)state;
	struct rtmp_stream *stream = start_stream(false, 900);
	assert_true(keyframe(stream, 0, 0));
	for (int ms = STEP; ms <= 900; ms += STEP)
		assert_true(video(stream, 0, ms, ms % 200 ? OBS_NAL_PRIORITY_DISPOSABLE : OBS_NAL_PRIORITY_HIGH));
	assert_int_equal(rtmp_stream_dropped_frames(stream), 0);
	assert_true(pframe(stream, 0, 1000));
	assert_int_equal(rtmp_stream_dropped_frames(stream), 5); /* the B-frames */
	assert_int_equal(look(stream).others, 5);
	end_stream(stream);

	stream = start_stream(false, 900);
	fill(stream, 1100);
	assert_int_equal(rtmp_stream_dropped_frames(stream), 0);
	assert_false(pframe(stream, 0, 1200));
	assert_int_equal(rtmp_stream_dropped_frames(stream), 12);
	assert_int_equal(encoder_bitrate(), 6000);
	end_stream(stream);
}

/* A send that never returns gives no estimate, so the bitrate stays. */
static void a_blocked_send_still_drops(void **state)
{
	(void)state;
	struct rtmp_stream *stream = start_stream(true, 900);
	assert_int_equal(stream->dbr_est_bitrate, 0);
	fill(stream, 5300);
	assert_int_equal(rtmp_stream_dropped_frames(stream), 53);
	assert_int_equal(encoder_bitrate(), 6000);
	end_stream(stream);
}

/* A P-frame needs the frames before it on its own track. */
static void each_track_waits(bool dynamic_bitrate, int full)
{
	struct rtmp_stream *stream = start_stream(dynamic_bitrate, 900);
	stream->video_codec[1] = CODEC_H264;
	keyframe(stream, 0, 0);
	keyframe(stream, 1, 0);
	int ms = STEP;
	for (; ms <= full; ms += STEP) {
		pframe(stream, 0, ms);
		pframe(stream, 1, ms);
	}
	assert_true(rtmp_stream_dropped_frames(stream) > 0);
	assert_int_equal(look(stream).others, 0);

	assert_true(keyframe(stream, 0, ms));
	assert_false(pframe(stream, 1, ms));
	assert_true(pframe(stream, 0, ms + STEP));
	assert_false(pframe(stream, 1, ms + STEP));
	assert_true(rtmp_stream_congestion(stream) == 1.0f);
	assert_true(keyframe(stream, 1, ms + 2 * STEP));
	assert_true(pframe(stream, 1, ms + 3 * STEP));
	assert_true(rtmp_stream_congestion(stream) < 1.0f);
	end_stream(stream);
}

static void each_track_waits_for_its_own_keyframe(void **state)
{
	(void)state;
	each_track_waits(false, 1200);
}

static void each_track_waits_with_dynamic_bitrate(void **state)
{
	(void)state;
	each_track_waits(true, 5300);
}

/* The output is used again with one track, after a stream with two. */
static void a_track_of_the_last_stream_is_not_waited_for(void **state)
{
	(void)state;
	struct rtmp_stream *stream = start_stream(false, 900);
	stream->video_codec[1] = CODEC_H264;
	assert_true(init_connect(stream));
	fill(stream, 1200);
	assert_int_equal(rtmp_stream_dropped_frames(stream), 12);
	assert_true(rtmp_stream_congestion(stream) == 1.0f);
	assert_true(keyframe(stream, 0, 1300));
	assert_true(pframe(stream, 0, 1400));
	assert_true(rtmp_stream_congestion(stream) < 1.0f);
	end_stream(stream);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(up_to_five_seconds_only_the_bitrate_changes),
		cmocka_unit_test(over_five_seconds_audio_and_keyframes_stay),
		cmocka_unit_test(after_a_drop_the_video_waits_for_a_keyframe),
		cmocka_unit_test(a_longer_threshold_of_the_user_is_kept),
		cmocka_unit_test(without_dynamic_bitrate_nothing_changes),
		cmocka_unit_test(a_blocked_send_still_drops),
		cmocka_unit_test(each_track_waits_for_its_own_keyframe),
		cmocka_unit_test(each_track_waits_with_dynamic_bitrate),
		cmocka_unit_test(a_track_of_the_last_stream_is_not_waited_for),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
