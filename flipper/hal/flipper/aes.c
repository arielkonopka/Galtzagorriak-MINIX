/* AES1 (#584): the STM32WB55's hardware AES, for the disk's sector layer
 * and the key wrap.  Blocks of 16 bytes, ECB or CBC, 128- or 256-bit keys.
 * Byte order as FIPS-197: the key's first byte is the most significant of
 * KEYR3 (128) or KEYR7 (256); data goes in and out byte-swapped
 * (DATATYPE 10), so memory order is AES order.
 *
 * Decryption needs the decryption key: the unit derives it (MODE 01) into
 * its key registers, which then no longer hold the encryption key.  So a
 * key given here is kept in hal_aes_setkey's copy and written again
 * before an encryption that follows a decryption.  (A key loaded by CPU2
 * from its secure storage, #584 step 4, cannot be written again by us:
 * that path will ask CPU2 to load it again.)
 *
 * All of it runs in the caller's context with the unit's registers; one
 * user at a time (the disk task).  RAM: the 32 B key copy and a flag. */
#include <stdint.h>
#include <string.h>
#include "stm32wbxx.h"
#include "hal.h"

static uint32_t akey[8];		/* the key, as KEYR words */
static uint8_t alen;			/* 16 or 32; 0: none */
static uint8_t aderived;		/* the registers hold the decryption key */

static uint32_t be32(const uint8_t *p)
{
	return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16
	     | (uint32_t) p[2] << 8 | p[3];
}

static void put32(uint8_t *p, uint32_t v)	/* little-endian word to memory */
{
	memcpy(p, &v, 4);
}

static uint32_t get32(const uint8_t *p)
{
	uint32_t v;

	memcpy(&v, p, 4);
	return v;
}

static void aes_clock(void)
{
	RCC->AHB2ENR |= RCC_AHB2ENR_AES1EN;
	(void) RCC->AHB2ENR;
}

static void key_regs(void)
{
	AES1->CR &= ~AES_CR_EN;
	if (alen == 32) {
		AES1->KEYR7 = akey[0]; AES1->KEYR6 = akey[1];
		AES1->KEYR5 = akey[2]; AES1->KEYR4 = akey[3];
		AES1->KEYR3 = akey[4]; AES1->KEYR2 = akey[5];
		AES1->KEYR1 = akey[6]; AES1->KEYR0 = akey[7];
	} else {
		AES1->KEYR3 = akey[0]; AES1->KEYR2 = akey[1];
		AES1->KEYR1 = akey[2]; AES1->KEYR0 = akey[3];
	}
	aderived = 0;
}

static int aes_wait(void)
{
	uint32_t n = 1000000;

	while (!(AES1->SR & AES_SR_CCF))
		if (--n == 0) return -1;
	AES1->CR |= AES_CR_CCFC;
	return 0;
}

int hal_aes_setkey(const uint8_t *k, unsigned len)
{
	unsigned i;

	if (len != 16 && len != 32) return -1;
	aes_clock();
	for (i = 0; i < len / 4; i++) akey[i] = be32(k + 4 * i);
	alen = (uint8_t) len;
	AES1->CR = len == 32 ? AES_CR_KEYSIZE : 0;
	key_regs();
	return 0;
}

void hal_aes_forget(void)
{
	memset(akey, 0, sizeof akey);
	alen = 0;
	aes_clock();
	AES1->CR = 0;
	AES1->KEYR0 = AES1->KEYR1 = AES1->KEYR2 = AES1->KEYR3 = 0;
	AES1->KEYR4 = AES1->KEYR5 = AES1->KEYR6 = AES1->KEYR7 = 0;
}

/* n bytes (a multiple of 16) from in to out (may be the same buffer).
 * enc: 1 encrypt, 0 decrypt.  iv: 16 B for CBC, NULL for ECB; on return it
 * holds the chaining value for a following call.  0, or -1. */
int hal_aes_crypt(int enc, uint8_t *iv, const uint8_t *in, uint8_t *out,
		  unsigned n)
{
	uint32_t cr;
	uint8_t last[16];
	unsigned i;

	if (alen == 0 || n % 16) return -1;
	aes_clock();
	cr = (alen == 32 ? AES_CR_KEYSIZE : 0) | AES_CR_DATATYPE_1
	   | (iv != NULL ? AES_CR_CHMOD_0 : 0);
	if (enc) {
		if (aderived) key_regs();
		AES1->CR = cr;			/* MODE 00 */
	} else {
		if (!aderived) {
			AES1->CR = (cr & ~AES_CR_CHMOD) | AES_CR_MODE_0;
			AES1->CR |= AES_CR_EN;	/* derive the decryption key */
			if (aes_wait() < 0) goto bad;
			aderived = 1;
		}
		AES1->CR = cr | AES_CR_MODE_1;	/* MODE 10 */
	}
	if (iv != NULL) {
		AES1->IVR3 = be32(iv); AES1->IVR2 = be32(iv + 4);
		AES1->IVR1 = be32(iv + 8); AES1->IVR0 = be32(iv + 12);
	}
	AES1->CR |= AES_CR_EN;
	for (; n > 0; n -= 16, in += 16, out += 16) {
		if (!enc && iv != NULL) memcpy(last, in, 16);
		for (i = 0; i < 16; i += 4) AES1->DINR = get32(in + i);
		if (aes_wait() < 0) goto bad;
		for (i = 0; i < 16; i += 4) put32(out + i, AES1->DOUTR);
		if (iv != NULL) memcpy(iv, enc ? out : last, 16);
	}
	AES1->CR &= ~AES_CR_EN;
	return 0;
bad:
	AES1->CR &= ~AES_CR_EN;
	return -1;
}

#ifdef AES_KAT
/* FIPS-197 C.1 and C.3, and a CBC round trip: kprintf at boot (bench). */
void hal_aes_kat(void)
{
	static const uint8_t k[32] = {
		0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,
		16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31 };
	static const uint8_t pt[16] = { 0x00,0x11,0x22,0x33,0x44,0x55,0x66,0x77,
		0x88,0x99,0xaa,0xbb,0xcc,0xdd,0xee,0xff };
	static const uint8_t c128[16] = { 0x69,0xc4,0xe0,0xd8,0x6a,0x7b,0x04,0x30,
		0xd8,0xcd,0xb7,0x80,0x70,0xb4,0xc5,0x5a };
	static const uint8_t c256[16] = { 0x8e,0xa2,0xb7,0xca,0x51,0x67,0x45,0xbf,
		0xea,0xfc,0x49,0x90,0x4b,0x49,0x60,0x89 };
	uint8_t b[64], iv[16], iv2[16], d[64];
	uint32_t t0;
	int r1, r2, r3, r4, i;

	hal_aes_setkey(k, 16);
	hal_aes_crypt(1, NULL, pt, b, 16);
	r1 = memcmp(b, c128, 16) == 0;
	hal_aes_crypt(0, NULL, b, b, 16);
	r2 = memcmp(b, pt, 16) == 0;
	hal_aes_setkey(k, 32);
	hal_aes_crypt(1, NULL, pt, b, 16);
	r3 = memcmp(b, c256, 16) == 0;
	for (i = 0; i < 64; i++) d[i] = (uint8_t) (i * 7);
	memset(iv, 0x5a, 16); memcpy(iv2, iv, 16);
	hal_aes_crypt(1, iv, d, b, 64);		/* encrypt after a decrypt */
	hal_aes_crypt(0, iv2, b, b, 64);
	r4 = memcmp(b, d, 64) == 0;
	t0 = DWT->CYCCNT;
	for (i = 0; i < 32; i++) hal_aes_crypt(i & 1, iv, d, d, 512 / 32 * 2);
	t0 = DWT->CYCCNT - t0;
	kprintf("aes: KAT 128 %s, dec %s, 256 %s, CBC %s; 32 x 32 B alternating: %lu cycles\n",
		r1 ? "ok" : "FAIL", r2 ? "ok" : "FAIL", r3 ? "ok" : "FAIL",
		r4 ? "ok" : "FAIL", (unsigned long) t0);
	hal_aes_forget();
}
#endif
