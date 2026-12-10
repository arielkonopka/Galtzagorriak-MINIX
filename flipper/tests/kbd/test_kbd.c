/* test_kbd - bootkbd.c on the PC (#642): reports into keys. */
#include <stdio.h>
#include <string.h>
#include "bootkbd.h"

static int bad, good;
static unsigned char us[256], de[256];

static void check(int ok, const char *what)
{
	if (ok) good++;
	else { bad++; printf("FAIL %s\n", what); }
}

static int load(unsigned char *kl, const char *p)
{
	FILE *f = fopen(p, "rb");
	int n;

	if (!f) return -1;
	n = (int) fread(kl, 1, 256, f);
	fclose(f);
	return n == 256 ? 0 : -1;
}

/* One report: mods, keys (0-ended, up to 6); the outputs. */
static int rep(unsigned char *prev, const unsigned char *kl, int console,
	       int mods, const unsigned char *keys, int *out)
{
	unsigned char r[8];
	int i;

	memset(r, 0, sizeof r);
	r[0] = (unsigned char) mods;
	for (i = 0; i < 6 && keys[i]; i++) r[2 + i] = keys[i];
	return bk_keys(prev, r, kl, console, out, BK_MAXOUT);
}

int main(int argc, char **argv)
{
	unsigned char p[6];
	int o[BK_MAXOUT], n;

	if (argc < 3 || load(us, argv[1]) < 0 || load(de, argv[2]) < 0) {
		printf("usage: test_kbd en-US.kl de-DE.kl\n");
		return 2;
	}
	memset(p, 0, 6);
	n = rep(p, us, 1, 0, (const unsigned char *) "\x04", o);
	check(n == 1 && o[0] == 'a', "a");
	n = rep(p, us, 1, 0, (const unsigned char *) "\x04", o);
	check(n == 0, "a held: nothing new");
	n = rep(p, us, 1, 0, (const unsigned char *) "", o);
	check(n == 0, "all up");
	n = rep(p, us, 1, 0x02, (const unsigned char *) "\x04", o);
	check(n == 1 && o[0] == 'A', "Shift a");
	n = rep(p, us, 1, 0x20, (const unsigned char *) "\x1E", o);
	check(n == 1 && o[0] == '!', "right Shift 1 = !");
	n = rep(p, us, 1, 0x01, (const unsigned char *) "\x06", o);
	check(n == 1 && o[0] == 3, "Ctrl c = 3");
	n = rep(p, us, 1, 0, (const unsigned char *) "\x28\x2A\x2B\x29", o);
	check(n == 4 && o[0] == '\r' && o[1] == '\b' && o[2] == '\t'
	      && o[3] == 0x1B, "console: Enter Backspace Tab Esc");
	memset(p, 0, 6);
	n = rep(p, us, 1, 0, (const unsigned char *) "\x52", o);
	check(n == 3 && o[0] == 0x1B && o[1] == '[' && o[2] == 'A',
	      "console: Up = ESC [ A");
	memset(p, 0, 6);
	n = rep(p, us, 0, 0, (const unsigned char *) "\x52\x51\x50\x4F", o);
	check(n == 4 && o[0] == (BK_BTN | 1) && o[1] == (BK_BTN | 2)
	      && o[2] == (BK_BTN | 4) && o[3] == (BK_BTN | 8), "GUI: arrows");
	memset(p, 0, 6);
	n = rep(p, us, 0, 0, (const unsigned char *) "\x28\x29\x2A", o);
	check(n == 3 && o[0] == (BK_BTN | 0x10) && o[1] == (BK_BTN | 0x20)
	      && o[2] == (BK_BTN | 0x20), "GUI: Enter OK, Esc Backspace Back");
	memset(p, 0, 6);
	n = rep(p, us, 1, 0, (const unsigned char *) "\x45", o);
	check(n == 1 && o[0] == (BK_BTN | 0x20), "F12 = Back on the console");
	memset(p, 0, 6);
	n = rep(p, us, 0, 0, (const unsigned char *) "\x04", o);
	check(n == 1 && o[0] == 'a', "GUI: letters still typed");
	memset(p, 0, 6);
	n = rep(p, de, 1, 0, (const unsigned char *) "\x1C", o);
	check(n == 1 && o[0] == 'z', "de-DE: the Y key is z");
	memset(p, 0, 6);
	n = rep(p, us, 1, 0, (const unsigned char *) "\x01\x01\x01", o);
	check(n == 0, "roll-over error: nothing");
	memset(p, 0, 6);
	n = rep(p, us, 1, 0, (const unsigned char *) "\x04\x05\x06\x07\x08\x09", o);
	check(n == 6 && o[0] == 'a' && o[5] == 'f', "6 keys at once");
	n = rep(p, us, 1, 0, (const unsigned char *) "\x05\x0A", o);
	check(n == 1 && o[0] == 'g', "one more while b held");
	printf("test_kbd: %d ok, %d failed\n", good, bad);
	return bad != 0;
}
