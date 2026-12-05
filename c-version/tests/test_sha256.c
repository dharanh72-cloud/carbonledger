/* SHA-256 known-answer tests (FIPS 180-4 / NIST vectors). */
#include <stdio.h>
#include <string.h>
#include "sha256.h"

static int failures = 0;

static void check(const char *name, const void *data, size_t len, const char *want_hex) {
    Hash256 h;
    char got[65];
    sha256(data, len, &h);
    hash_to_hex(&h, got);
    if (strcmp(got, want_hex) == 0) {
        printf("  ok   - sha256: %s\n", name);
    } else {
        printf("  FAIL - sha256: %s\n         got  %s\n         want %s\n", name, got, want_hex);
        failures++;
    }
}

int main(void) {
    check("empty string", "", 0,
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    check("\"abc\"", "abc", 3,
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const char *two_block = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    check("two-block message (448 bits)", two_block, strlen(two_block),
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    /* one million 'a', fed in uneven chunks to exercise the buffering */
    Sha256Ctx c;
    Hash256 h;
    char got[65], chunk[997];
    memset(chunk, 'a', sizeof(chunk));
    sha256_init(&c);
    size_t left = 1000000;
    while (left > 0) {
        size_t n = left < sizeof(chunk) ? left : sizeof(chunk);
        sha256_update(&c, chunk, n);
        left -= n;
    }
    sha256_final(&c, &h);
    hash_to_hex(&h, got);
    if (strcmp(got, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0)
        printf("  ok   - sha256: one million 'a' in uneven chunks\n");
    else { printf("  FAIL - sha256: one million 'a'\n         got %s\n", got); failures++; }

    Hash256 parsed;
    if (hash_from_hex(got, &parsed) && hash_equal(&parsed, &h) && !hash_from_hex("zz", &parsed))
        printf("  ok   - hex round trip, bad hex rejected\n");
    else { printf("  FAIL - hex round trip\n"); failures++; }

    printf("sha256 tests: failures=%d\n", failures);
    return failures ? 1 : 0;
}
