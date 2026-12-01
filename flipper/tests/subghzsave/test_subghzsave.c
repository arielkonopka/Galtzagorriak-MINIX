/* SPDX-License-Identifier: GPL-3.0-or-later
 * test_subghzsave - `subghz rx -o OUT` (issue #424 item 3, Seed capturer):
 * the save_packet() path of flipper/cmds/subghz.c, exercised directly
 * against a RAW capture rather than /dev/subghzraw (not present on the
 * host).  Feeds vectors/doorhan_raw.sub (a KeeLoq frame, already used by
 * flipper/tests/subghz's own round-trip test) through a receiver, then
 * does exactly what save_packet() does: build a SubGhzRadioPreset,
 * subghz_protocol_decoder_base_serialize(), flipper_format_save(); then
 * re-reads the file and checks Filetype/Protocol/Frequency/Key are there.
 *
 * This checks the CLI glue this issue added, not the vendored protocol
 * internals (byte-for-byte Unleashed, already covered by subghztest's
 * round trips).  The Seed field that a BFT/Erreka/Monarch/Phantom_Hiland/
 * Dea_Mio capture gets (secplus_v2.c's neighbour in keeloq.c) needs a
 * keystore entry for that manufacturer name to fire, and the test suite
 * runs with no keystore at all (spec D.3: no manufacturer data shipped,
 * not even as a test fixture) -- so that branch is exercised by Unleashed
 * only on a real capture, device-tested per #109.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sgfile.h>
#include <subghz/registry.h>
#include <subghz/protocols/keeloq.h>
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

static SubGhzProtocolDecoderBase *fired;

static void on_packet(SubGhzReceiver *r, SubGhzProtocolDecoderBase *d, void *ctx)
{
	(void) r;
	(void) ctx;
	if (fired == NULL) fired = d;
}

int main(int argc, char **argv)
{
	const char *vecdir = argc > 1 ? argv[1] : "vectors";
	char path[256], out[256];
	SubGhzEnvironment *env;
	SubGhzReceiver *rx;
	SgFile s;
	const char *why;
	bool level;
	uint32_t us;
	FlipperFormat *ff;
	SubGhzRadioPreset preset;
	FuriString *str;
	uint32_t hz = 0;

	snprintf(path, sizeof path, "%s/doorhan_raw.sub", vecdir);
	snprintf(out, sizeof out, "%s/.subghzsave_out.sub", vecdir);

	env = sg_env_alloc("/nonexistent", NULL);	/* D.3: no keystore */
	rx = subghz_receiver_alloc_init(env);
	subghz_receiver_set_filter(rx, SubGhzProtocolFlag_Decodable);
	subghz_receiver_set_rx_callback(rx, on_packet, NULL);

	CHECK(sg_open(&s, path, &why) == 0, "cannot open %s: %s", path, why);
	while (sg_raw_next(&s, &level, &us) == 1)
		subghz_receiver_decode(rx, level, us);
	subghz_receiver_decode(rx, false, 20000);
	sg_close(&s);
	CHECK(fired != NULL, "no packet decoded from %s", path);
	if (fired == NULL) goto done;

	/* save_packet()'s own steps */
	ff = flipper_format_string_alloc();
	preset.name = furi_string_alloc_set("AM650");
	preset.frequency = 433920000;
	preset.data = NULL;
	preset.data_size = 0;
	CHECK(subghz_protocol_decoder_base_serialize(fired, ff, &preset) == SubGhzProtocolStatusOk,
	      "serialize failed");
	CHECK(flipper_format_save(ff, out), "flipper_format_save failed");
	furi_string_free(preset.name);
	flipper_format_free(ff);

	/* re-read the file as a fresh user would see it */
	ff = flipper_format_string_alloc();
	CHECK(flipper_format_file_open_existing(ff, out), "cannot re-open %s", out);
	str = furi_string_alloc();
	CHECK(flipper_format_read_string(ff, "Filetype", str)
	      && !strcmp(furi_string_get_cstr(str), "Flipper SubGhz Key File"),
	      "wrong Filetype");
	flipper_format_rewind(ff);
	CHECK(flipper_format_read_string(ff, "Protocol", str)
	      && !strcmp(furi_string_get_cstr(str), SUBGHZ_PROTOCOL_KEELOQ_NAME),
	      "wrong Protocol: %s", furi_string_get_cstr(str));
	flipper_format_rewind(ff);
	CHECK(flipper_format_read_uint32(ff, "Frequency", &hz, 1) && hz == 433920000,
	      "wrong Frequency: %lu", (unsigned long) hz);
	flipper_format_rewind(ff);
	CHECK(flipper_format_key_exist(ff, "Key"), "no Key line");
	furi_string_free(str);
	flipper_format_free(ff);
	remove(out);

done:
	subghz_receiver_free(rx);
	sg_env_free(env);
	printf("%d checks, %d failures\n", checks, failures);
	return failures != 0;
}
