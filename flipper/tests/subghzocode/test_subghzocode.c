/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_subghzocode - `subghz ocode` (issue #424 item 4, Nice O-Code): the
 * CLI glue in flipper/cmds/subghz.c's cmd_ocode(), exercised directly
 * against a RAW capture rather than /dev/subghzraw (not present on the
 * host).
 *
 * This is plumbing only: find the Nice FloR-S slot by name (as cmd_ocode
 * does, via subghz_receiver_search_decoder_base_by_name()), set its own
 * decoder_base callback directly (subghz_protocol_decoder_base_set_decoder_
 * callback(), not subghz_receiver_set_rx_callback()), and feed it straight
 * (d->protocol->decoder->feed(), not subghz_receiver_decode()) -- the
 * point being that subghz_receiver_reset() is never called on it, so
 * repeated feeding is exactly what cmd_ocode does for a certificate's
 * repeats.  vectors/nice_flor_s_raw.sub (already used by subghztest's own
 * round trip) holds one frame, not a full 20-repeat certificate, so this
 * checks the callback fires, fires again on a second feeding of the same
 * frame (proving nothing reset it between), and that save (serialize +
 * flipper_format_save, as save_packet_ocode() does) succeeds each time --
 * not that a real certificate's held_lo/held_hi actually resolve, which
 * needs a live Nice remote in its programming mode (device-tested per
 * #109).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sgfile.h>
#include <subghz/registry.h>
#include <subghz/protocols/nice_flor_s.h>
#include <lib/flipper_format/flipper_format.h>

static int failures;
static int checks;

#define CHECK(cond, ...)                   \
	do {                                \
		checks++;                   \
		if (!(cond)) {               \
			failures++;          \
			printf("FAIL: " __VA_ARGS__); \
			printf("\n");        \
		}                            \
	} while (0)

static int fires;

static void on_ocode(SubGhzProtocolDecoderBase *d, void *ctx)
{
	(void) d;
	(void) ctx;
	fires++;
}

static int feed_file(SubGhzProtocolDecoderBase *d, const char *path)
{
	SgFile s;
	const char *why;
	bool level;
	uint32_t us;
	int r;

	if (sg_open(&s, path, &why) < 0) return 0;
	while ((r = sg_raw_next(&s, &level, &us)) == 1)
		d->protocol->decoder->feed(d, level, us);
	d->protocol->decoder->feed(d, false, 20000);
	sg_close(&s);
	return r >= 0;
}

int main(int argc, char **argv)
{
	const char *vecdir = argc > 1 ? argv[1] : "vectors";
	char path[256], out[256];
	SubGhzEnvironment *env;
	SubGhzReceiver *rx;
	SubGhzProtocolDecoderBase *d;
	FlipperFormat *ff;
	SubGhzRadioPreset preset;

	snprintf(path, sizeof path, "%s/nice_flor_s_raw.sub", vecdir);
	snprintf(out, sizeof out, "%s/.subghzocode_out.sub", vecdir);

	env = sg_env_alloc("/nonexistent", NULL);	/* D.3: no keystore */
	rx = subghz_receiver_alloc_init(env);

	d = subghz_receiver_search_decoder_base_by_name(rx,
		SUBGHZ_PROTOCOL_NICE_FLOR_S_NAME);
	CHECK(d != NULL, "Nice FloR-S not found by name in the registry");
	if (d == NULL) goto done;
	subghz_protocol_decoder_base_set_decoder_callback(d, on_ocode, NULL);

	CHECK(feed_file(d, path), "bad RAW_Data in %s", path);
	CHECK(fires >= 1, "no callback fired from %s", path);

	/* fed again, with no reset between: if subghz_receiver_reset() (or
	 * anything else) had wiped the decoder, a second well-formed frame
	 * still decodes fine either way, so what this actually proves is
	 * narrower -- that cmd_ocode's path (search-by-name, feed directly,
	 * no subghz_receiver_decode/reset in between) does not itself crash
	 * or need re-initializing between repeats. */
	CHECK(feed_file(d, path), "bad RAW_Data on second feeding of %s", path);
	CHECK(fires >= 2, "no callback fired on second feeding (unexpectedly "
		"reset?)");

	/* save_packet_ocode()'s own steps, as cmd_ocode's -o does on every
	 * repeat (overwriting OUT, not stopping at the first) */
	ff = flipper_format_string_alloc();
	preset.name = furi_string_alloc_set("AM650");
	preset.frequency = 433920000;
	preset.data = NULL;
	preset.data_size = 0;
	CHECK(subghz_protocol_decoder_base_serialize(d, ff, &preset) == SubGhzProtocolStatusOk,
	      "serialize failed");
	CHECK(flipper_format_save(ff, out), "flipper_format_save failed");
	furi_string_free(preset.name);
	flipper_format_free(ff);
	remove(out);

done:
	subghz_receiver_free(rx);
	sg_env_free(env);
	printf("%d checks, %d failures\n", checks, failures);
	return failures != 0;
}
