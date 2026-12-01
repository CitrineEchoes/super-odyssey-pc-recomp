// (tests/codemod_os_test.c's hand-made trampoline: a module's text as LibHakkun leaves it - its words, and in its pool a
// backup {origInstr, B T+4} of a game function T (t: its address, outside this text). A file of its own: a test's own
// writes are folded by this compiler for an object it knows, and this file's text is the memory the resolver reads.)
#include <stdint.h>

// (The caller's memory, written as such: the words this file writes are the caller's, and the caller's reads of them are
// its own - a compiler told both would have the one where the other was last computed.)
void rt_tramp_words(uint32_t *text, uint32_t *loaded, uint32_t n, uint64_t at, uint64_t t, uint32_t t_word) {
    enum { B = 0x100, BAD_W0 = 0x110, NO_B = 0x1E0 };  // (B: the pool's backups)
    volatile uint32_t *live = text, *img = loaded;
    for (uint32_t i = 0; i < n; i++) img[i] = 0xB0000000u + i;  // (the image's words: each its own)
    for (uint32_t i = 0; i < n; i++) live[i] = img[i];
    live[B / 4] = t_word;  // (origInstr: the word that was at T)
    live[B / 4 + 1] = 0x14000000u | ((((t + 4) - (at + B + 4)) / 4) & 0x03FFFFFFu);  // (`B T+4`: T is outside this text)
    live[BAD_W0 / 4] = t_word ^ 1u;  // (not T's original word: the FATAL's)
    live[BAD_W0 / 4 + 1] = live[B / 4 + 1];
    live[NO_B / 4] = t_word;  // (no B back to T + 4: the FATAL's)
    live[NO_B / 4 + 1] = 0xD503201F;
}
