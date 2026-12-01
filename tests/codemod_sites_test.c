// Code mods: the live sites' runtime (runtime/codemod_sites.c) without a game (docs/smoo-plus.md).
//
// The words a mod writes are run, each, and what codemod_exec makes of it is checked:
//   - the registers it leaves: against Unicorn (the AArch64 emulator tools/test_lift.py uses - its C API, whose static
//     library and headers are in the generator's venv; the Makefile's test-codemod-sites links them), running the same
//     word from the same registers;
//   - the flags: a CMP / CMN's NZCV from the encoding's own arithmetic (N, Z of a - b or a + b, C: no borrow or a carry
//     out, V: its sign did not fit the width), over this file's registers. Unicorn is not the oracle for those (its
//     NZCV for an immediate CMP is as if the immediate were x0), nor for the jumps' targets (below);
//   - the jumps: where control goes and what x30 holds - and, as in the game, a jump's tail call ends the word, so each
//     runs in a child process;
//   - an entry site, for switching between its lifted body (f_X_original) and the mod's word, and a mid site for its
//     original instruction and for a nop that runs on - the generator's two shapes (tools/gen.py's Sites.wrap_entry and
//     Sites.mid_check), hand-written here;
//   - a word the runtime has no answer to: it stops at once (runtime/rt.h's FATAL), which a child process shows.
//
// The words go through memory, never a register: the runtime reads the word at the site, as the lifted code does, so a
// word lost on the way (CODEGEN.md: this compiler miscompiles some expressions in some builds) fails this test, rather
// than being read as the runtime's.
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "cpu.h"  // Cpu, and the runtime's own (runtime/cpu.h)
#include "codemod_sites.h"
#include <unicorn/unicorn.h>

// ---- the runtime's neighbours
int g_mod_rt = 1;  // (a definition of rt_dispatch takes it, as runtime/gamelib.h's modules do)
typedef struct {
    uint64_t pc, x30;
    int n, child, fd;  // (child: a fork that runs one word, its jump reported through fd)
} Dispatch;
static Dispatch g_dispatch;
// cpu.h: where the lifted code goes (a site's jump): it runs the guest function there and returns when it returns, as
// a lifted blr does. Here it records where, and returns.
void rt_dispatch(Cpu *c) {
    g_dispatch.pc = c->pc;
    g_dispatch.x30 = c->x[30];
    g_dispatch.n++;
    if (g_dispatch.child) {
        char line[64];
        int n = snprintf(line, sizeof line, "%llx %llx %d\n", (unsigned long long)c->pc, (unsigned long long)c->x[30],
                         g_dispatch.n);
        if (write(g_dispatch.fd, line, (size_t)n) > 0) {}
        _exit(0);
    }
}

// runtime/rt.h's FATAL ends in rt_fatal_trace (the game's crash report), declared noreturn: the message goes on, then
// _exit(3) - the tests that mean to reach it watch that from a child process. (It must not return: FATAL goes on.)
void rt_fatal_trace(void) {
    fflush(stderr);
    _exit(3);
    for (;;) {}  // (never: noreturn)
}

static int g_fail, g_nok;
static void check(int ok, const char *fmt, ...) {
    char line[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (ok) g_nok++;
    else g_fail++;
    fprintf(stderr, "%s%s\n", ok ? "  ok   " : "  FAIL ", line);
}

static Cpu fresh(void) {
    Cpu c;
    memset(&c, 0, sizeof c);
    return c;
}

// The site: CODE is its address (16 words of this file's, which a test may fill), CODE + 4 the instruction after it
static uint32_t g_code[16];
#define CODE ((uint64_t)(uintptr_t)g_code)

// ---- Unicorn
static uc_engine *g_uc;
#define GUEST 0x40000000ull  // (a "function" a register points at: a ret)

static void uc_setup(void) {
    if (uc_open(UC_ARCH_ARM64, UC_MODE_ARM, &g_uc) != UC_ERR_OK) {
        fprintf(stderr, "codemod_sites_test: uc_open failed\n");
        exit(2);
    }
    uc_mem_map(g_uc, GUEST, 0x1000, UC_PROT_ALL);
    uc_mem_map(g_uc, CODE & ~0xFFFull, 0x2000, UC_PROT_ALL);
    uint32_t ret = 0xD65F03C0u;  // ret
    uc_mem_write(g_uc, GUEST, &ret, 4);
    uc_mem_write(g_uc, CODE + 0x100, &ret, 4);  // (Unicorn's own copy of the site's words: not the one the runtime reads)
}

// ---- what Unicorn makes of the words at TEST (a copy of what the test put at CODE), from `in`'s registers and flags
#define TEST (CODE + 0x100)
typedef struct {
    uint64_t x[31], nzcv, pc, x30;
    int ok;  // (what x30 holds when it is the instruction's own)
    uc_err err;
} Emu;

static Emu emu_run(const Cpu *in, int nword) {
    Emu e = {0};
    for (int i = 0; i < 31; i++) {
        uint64_t v = in->x[i];
        uc_reg_write(g_uc, UC_ARM64_REG_X0 + i, &v);
    }
    uint64_t nzcv = in->nzcv;
    uc_reg_write(g_uc, UC_ARM64_REG_NZCV, &nzcv);
    e.err = uc_emu_start(g_uc, TEST, TEST + 4, 0, (size_t)(nword > 0 ? nword : 1));
    for (int i = 0; i < 31; i++) uc_reg_read(g_uc, UC_ARM64_REG_X0 + i, &e.x[i]);
    uc_reg_read(g_uc, UC_ARM64_REG_NZCV, &e.nzcv);
    uc_reg_read(g_uc, UC_ARM64_REG_PC, &e.pc);
    uint64_t x30 = 0;
    uc_reg_read(g_uc, UC_ARM64_REG_X30, &x30);
    e.x30 = x30;
    e.ok = e.err == UC_ERR_OK;
    return e;
}

// ---- one word: the runtime's answer, and Unicorn's
// The registers it starts from: small, distinct values (each instruction's field lands on one)
static const uint64_t IN_X[31] = {
    0x11, 0x22, 0x1234, 0x80000000ull, 0x0123456789ABCDEFull, 5, 0xFFFFFFFFull, 0x7F, 0x63, 0x99, 0x0123, 0x1F, 0x40, 2,
    1, 0, 0x55, 0xFFFF, 0x100, 0xFE, 0x7FFFFFFF, 0x8000, 0xAB, 0xDEADBEEF, 0x12345678, 9, 0x30, 0xF0F0, 0x10, 0x7F7F,
    0xABC,
};

// The word at `w` (a pointer to memory, so no register carries it), at CODE; copied to TEST for Unicorn. (Returns: what
// is at the site: the word, or a codegen's change of it - which is this test's own failure.)
static uint32_t put_at(int i, const uint32_t *w) {
    uint32_t at;
    memcpy(&at, w, sizeof at);  // (the caller's word, from its own memory)
    memcpy(&g_code[i], &at, sizeof at);
    uint32_t at_site;
    memcpy(&at_site, &g_code[i], sizeof at_site);
    uc_mem_write(g_uc, TEST + 4 * (uint64_t)i, &at_site, sizeof at_site);  // (Unicorn's copy of what is at the site)
    return at_site;
}

// A jump's word, in a child process (rt_dispatch ends it there). 1 - control left - and g_dispatch has what it saw;
// 0: it didn't leave (a pipe or a wait failed: the test's own).
static int run_jump(Cpu *r, uint32_t at) {
    int fds[2];
    if (pipe(fds) != 0) return 0;
    fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fds[1], 2);  // (a fatal, if the word comes to one, is the parent's to see: not here)
        close(fds[0]);
        g_dispatch.child = 1, g_dispatch.fd = fds[1];  // (kept open: the jump's report goes through it)
        codemod_site_test_exec(r, CODE, at);
        _exit(0);  // (no dispatch: the word didn't leave the lifted code)
    }
    close(fds[1]);
    char buf[128] = "";
    ssize_t n = read(fds[0], buf, sizeof buf - 1);
    int status = 0;
    waitpid(pid, &status, 0);
    close(fds[0]);
    if (n > 0) {
        unsigned long long pc = 0, x30 = 0;
        int k = 0;
        if (sscanf(buf, "%llx %llx %d", &pc, &x30, &k) == 3) {
            g_dispatch.pc = pc, g_dispatch.x30 = x30, g_dispatch.n = k;
            return 1;
        }
    }
    g_dispatch.n = 0;
    return 0;
}

static uint32_t put(const uint32_t *w) { return put_at(0, w); }

static void one_word_flags(const char *text, uint32_t word, uint64_t flags_want) {
    Cpu c = fresh();
    memcpy(c.x, IN_X, sizeof IN_X);
    c.nzcv = 0x30000000ull;  // (C and V: as the lifted code would have them)
    uint32_t at = put(&word);
    if (at != word) {
        check(0, "%-30s: wrote %#x, the site has %#x (this build's codegen)", text, word, at);
        return;
    }
    int is_jump = (at & 0x7C000000u) == 0x14000000u ||  // B / BL
                  (at & 0xFFFFFC1Fu) == 0xD65F0000u || (at & 0xFFFFFC1Fu) == 0xD61F0000u ||
                  (at & 0xFFFFFC1Fu) == 0xD63F0000u;
    Emu e = emu_run(&c, 1);
    // (a BR / BLR goes to a register's pointer - 0x6000, not mapped anywhere: Unicorn's own fetch error, and its pc is
    // then not a target; the runtime's is checked against the register, below.)
    int is_br = (at & 0xFFFFFC1Fu) == 0xD61F0000u || (at & 0xFFFFFC1Fu) == 0xD63F0000u;
    if (!e.ok && !is_br) {
        check(0, "%-30s uc_emu_start: %s", text, uc_strerror(e.err));
        return;
    }
    memset(&g_dispatch, 0, sizeof g_dispatch);
    Cpu r = c;
    int res = codemod_site_test_exec(&r, CODE, at);
    int is_bl = (at & 0xFC000000u) == 0x94000000u || (at & 0xFFFFFC1Fu) == 0xD63F0000u;  // (BL / BLR: a link)
    int is_ret = (at & 0xFFFFFC1Fu) == 0xD65F0000u;
    // (control left the lifted function: B / BR / RET give 1; a BL / BLR returns there and goes on: 0)
    int ok = res == (is_jump && !is_bl ? 1 : 0);
    char why[256] = "";
    // (where it jumped: Unicorn runs the word at its own copy, TEST, so its pc is the same distance from the site's
    // address as the runtime's is from CODE - and a B or BR to code that isn't mapped (a register's pointer) is
    // Unicorn's own fetch error: the target is still where the runtime's pc says)
    if (is_jump) {
        // (a RET goes to the value in its register - Unicorn's own run does not follow it: it ends at the next word -
        // so a RET's target is checked against the register it read, and a B / BR / BL / BLR's against Unicorn's pc)
        // (a RET dispatches nothing: the lifted function returns to its caller, x30)
        uint64_t want = is_br ? IN_X[(at >> 5) & 31] : e.pc - TEST + CODE;
        ok &= is_ret ? g_dispatch.n == 0 : g_dispatch.n == 1 && g_dispatch.pc == want;
    }
    else ok &= g_dispatch.n == 0;
    for (int i = 0; i < 30 && !is_jump; i++) {  // (a jump ran in a child: the parent's Cpu never saw it)
        if (i == 0 && at == 0x52800000u) continue;  // (mov w0, #0: x0 is also codemod_exec's own return value)
        if (r.x[i] != e.x[i]) {
            ok = 0;
            snprintf(why + strlen(why), sizeof why - strlen(why), " x%d %#llx/%#llx", i, (unsigned long long)r.x[i],
                     (unsigned long long)e.x[i]);
        }
    }
    // (the flags: a CMP / CMN's expected NZCV comes with the word, from the encoding; any other word leaves them as they
    // were - which Unicorn's answer checks)
    if (is_jump) {
        /* (the registers and flags are Unicorn's, from its own run; where it went is above) */
    } else if (flags_want) {
        if (r.nzcv != flags_want)
            ok = 0, snprintf(why + strlen(why), sizeof why - strlen(why), " NZCV %#llx/%#llx",
                             (unsigned long long)r.nzcv, (unsigned long long)flags_want);
    } else if (r.nzcv != e.nzcv) {
        ok = 0;
        snprintf(why + strlen(why), sizeof why - strlen(why), " NZCV %#llx/%#llx", (unsigned long long)r.nzcv,
                 (unsigned long long)e.nzcv);
    }
    // (x30: a BL / BLR's own return address, A + 4 - the caller's throughout a B / BR / RET, as the ISA has it)
    if (is_bl) ok &= g_dispatch.x30 == CODE + 4;
    if (is_jump && !is_bl && !is_ret) ok &= g_dispatch.x30 == IN_X[30];
    check(ok, "%-30s %s", text, why);
}

static void one_word(const char *text, uint32_t word) { one_word_flags(text, word, 0); }

static void the_words(void) {
    fprintf(stderr, "\n== the words a mod writes (codemod_exec, each against Unicorn)\n");
    static const struct { uint32_t w; const char *text; } words[] = {
        {0xD503201F, "nop"},
        {0x528000A2, "mov w2, #5"},
        {0x528003E2, "mov w2, #0x1f"},
        {0x52800000, "mov w0, #0"},
        {0xD2800021, "mov x1, #1"},
        {0xD29F0024, "movz x4, #0xf800"},
        {0xD2A24685, "movz x5, #0x1234, lsl 16"},
        {0x12800003, "movn w3, #0"},
        {0x92800064, "movn x4, #3"},
        {0x321A07E5, "orr w5, wzr, #0x60"},  // (a mov #imm the assembler writes: 0x60)
        {0x32001FE6, "mov w6, #0xff (orr)"},
        {0xB24003E7, "mov x7, #1 (orr)"},
        {0x7100041F, "cmp w0, #1"},   // (0x11 - 1 = 0x10: neither)
        {0x7100141F, "cmp w0, #5"},   // (0x11 - 5 = 0xc: neither)
        {0x6B02003F, "cmp w1, w2"},   // (0x22 - 0x1234: N)
        {0xF1400C1F, "cmp x0, #3, lsl 12"},  // (0x11 - 0x3000: N)
        {0xAB01001F, "cmn x0, x1"},   // (0x11 + 0x22 = 0x33: neither)
        {0x310FFD9F, "cmn w12, #0x3ff"},  // (0x40 + 0x3ff = 0x43f: neither)
        {0x14000003, "b +12"},
        {0x17FFFFFF, "b -4"},
        {0x94000002, "bl +8"},
        {0x97FFFFFF, "bl -4"},
        {0xD65F03C0, "ret"},
        {0xD61F0200, "br x16"},
        {0xD63F0280, "blr x20"},
    };
    for (unsigned i = 0; i < sizeof words / sizeof words[0]; i++) one_word(words[i].text, words[i].w);
    // (the flags: a CMP / CMN's NZCV from the encoding's arithmetic - N, Z of a - b (or a + b), C: no borrow (SUBS) or
    // a carry out (ADDS), V: its sign did not fit the width - over this file's registers: x0 0x11, x1 0x22, x2 0x1234,
    // x12 0x40. Unicorn is not the oracle for these: its answer here is as if the immediate were x0, and its NZCV for a
    // CMP is consistently wrong the same way (the words without flags, and the register forms, agree with the ISA).)
    static const struct { uint32_t w; uint64_t nzcv; const char *text; } cmps[] = {
        {0x7100041Fu, 0x20000000ull, "cmp w0, #1"},          // 0x11 - 1 = 0x10 (neither; no borrow)
        {0x7100141Fu, 0x20000000ull, "cmp w0, #5"},          // 0x11 - 5 = 0xc
        {0x7100441Fu, 0x60000000ull, "cmp w0, #0x11"},       // 0 (Z)
        {0x7100741Fu, 0x80000000ull, "cmp w0, #0x1d"},       // 0x11 - 0x1d = -0xc (N)
        {0x6B02003Fu, 0x80000000ull, "cmp w1, w2"},          // 0x22 - 0x1234 (N)
        {0xF1400C1Fu, 0x80000000ull, "cmp x0, #3, lsl 12"},  // 0x11 - 0x3000 (N)
        {0xAB01001Fu, 0x0ull, "cmn x0, x1"},                // 0x11 + 0x22 = 0x33: neither, no carry, no overflow
        {0x310FFD9Fu, 0x0ull, "cmn w12, #0x3ff"},           // 0x40 + 0x3ff = 0x43f: the same
    };
    for (unsigned i = 0; i < sizeof cmps / sizeof cmps[0]; i++) one_word_flags(cmps[i].text, cmps[i].w, cmps[i].nzcv);
    // (what a word is: the forms the generator's sites run, and the ones it warns of)
    check(!codemod_site_check_word(0xF9400000u) && !codemod_site_check_word(0x36000120u) &&
              codemod_site_check_word(0xD503201Fu) && codemod_site_check_word(0x14000001u),
          "codemod_site_check_word: ldr/tbz refused, nop/b taken");
    memset(g_code, 0, sizeof g_code);
    uc_mem_write(g_uc, TEST, g_code, sizeof g_code);
}

// ---- an entry site: the far form (ldr x16, #8; br x16; .quad target), then a word a mod can't have written there
static void the_entry(void) {
    fprintf(stderr, "\n== an entry site's far form\n");
    static const uint64_t target = 0x6000;
    uint64_t w0 = 0x58000050u, w1 = 0xD61F0200u;  // (the words, in memory: not through a register)
    memcpy(&g_code[0], &w0, 4);
    memcpy(&g_code[1], &w1, 4);
    memcpy(&g_code[2], &target, 8);
    Cpu c = fresh();
    c.x[30] = 0xABC;
    uint32_t at;
    memcpy(&at, g_code, sizeof at);
    if (at != 0x58000050u) {
        check(0, "the far form: wrote 0x58000050, the site has %#x (this build's codegen)", at);
    } else {
        memset(&g_dispatch, 0, sizeof g_dispatch);
        codemod_site_test_enter(&c, CODE, at);
        check(g_dispatch.n == 1 && g_dispatch.pc == target && g_dispatch.x30 == 0xABC,
              "ldr x16, #8; br x16; .quad 0x6000: %#llx", (unsigned long long)g_dispatch.pc);
    }
    memset(g_code, 0, sizeof g_code);
}

// ---- a word the runtime has no answer to: a loud stop, at once
static void the_fatal(uint32_t word, int entry) {
    int fds[2];
    char buf[512] = "";
    if (pipe(fds) != 0) {
        check(0, "pipe");
        return;
    }
    fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fds[1], 2);
        close(fds[0]), close(fds[1]);
        Cpu c = fresh();
        uint32_t at = put(&word);  // (in its own copy of the site: the child's)
        if (at != word) _exit(4);
        if (entry) codemod_site_test_enter(&c, CODE, at);
        else codemod_site_test_exec(&c, CODE, at);
        _exit(0);  // (if this is reached, it came back: it did not stop)
    }
    close(fds[1]);
    ssize_t n = read(fds[0], buf, sizeof buf - 1);
    buf[n > 0 ? n : 0] = 0;
    int status = 0;
    waitpid(pid, &status, 0);
    close(fds[0]);
    if (WIFEXITED(status) && WEXITSTATUS(status) == 4)
        check(0, "an unhandled word (%#010x): the word was lost on the way (this build's codegen)", word);
    else
        check(WIFEXITED(status) && WEXITSTATUS(status) == 3 && strstr(buf, "code mod:"),
              "an unhandled word (%#010x, %s) stops at once: %s", word, entry ? "an entry site" : "a mid site",
              strtok(buf, "\n"));
}

// ---- the generator's shapes (tools/gen.py's Sites.wrap_entry and Sites.mid_check), hand-written around this file's
static void f_entry_original(Cpu *c) {  // (the lifted body: it shows it ran)
    c->x[0] += 1;
}
// f_entry: Sites.wrap_entry's check around it - the word at CODE, then the runtime's codemod_enter or the body
void f_entry(Cpu *c) {
    if (__builtin_expect(*(volatile uint32_t *)(uintptr_t)CODE != 0xA9BF7BFDu, 0)) {
        uint32_t w = *(volatile uint32_t *)(uintptr_t)CODE;
        if (__builtin_expect(w != 0xA9BF7BFDu, 0)) {
            codemod_enter(c, CODE, w);
            return;
        }
    }
    f_entry_original(c);
}
#define MID_CODE (CODE + 4)  // (a site is one per address: the mid site is the instruction after the entry site's)
// f_mid: Sites.mid_check at a function's first instruction (the generator ends a function at a site, so the site is f_A's
// first word). That instruction is a b (+8); at its original the lifted code calls f_entry (the next instruction, +4),
// and a B at the site comes back to +4 - this - and goes on.
void f_mid(Cpu *c) {
    uint32_t at = *(volatile uint32_t *)(uintptr_t)MID_CODE;
    if (__builtin_expect(at != 0x14000000u, 0)) {
        if (codemod_site_test_exec(c, MID_CODE, at)) return;
    } else {
        g_dispatch.pc = MID_CODE + 8;  // (the lifted bl: to A + 8, back at A + 4)
        g_dispatch.x30 = MID_CODE + 4;
        g_dispatch.n++;
    }
    c->x[0] += 0x10;  // (A + 4: where the lifted code goes on)
}

// A site's function, run where its word may be a jump: a child process, so the jump's tail call ends it there (as it
// ends the game's function); 1 if the function came back - went on - 0 if it left. (Its registers are its own.)
static int site_call(void (*fn)(Cpu *), Cpu *c) {
    int fds[2];
    if (pipe(fds) != 0) return 1;
    fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[0]);
        g_dispatch.child = 1, g_dispatch.fd = fds[1];  // (a jump: rt_dispatch reports there, and _exit()s)
        fn(c);
        _exit(10);  // (it came back: went on)
    }
    close(fds[1]);
    char buf[128] = "";
    ssize_t n = read(fds[0], buf, sizeof buf - 1);
    int status = 0;
    waitpid(pid, &status, 0);
    close(fds[0]);
    if (n > 0) {
        unsigned long long pc = 0, x30 = 0;
        int k = 0;
        if (sscanf(buf, "%llx %llx %d", &pc, &x30, &k) == 3) {
            g_dispatch.pc = pc, g_dispatch.x30 = x30, g_dispatch.n = k;
            c->x[30] = x30;
        }
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 10;
}

static void the_sites(void) {
    fprintf(stderr, "\n== an entry site that switches, and a mid site\n");
    codemod_register_site(CODE, 0xA9BF7BFDu, CODEMOD_SITE_ENTRY, f_entry_original, "main");
    check(codemod_site_original(CODE) == f_entry_original, "the entry site's body, found by its address");
    uint32_t word;
    Cpu c;
    word = 0xA9BF7BFDu;
    put(&word);
    c = fresh(), c.x[0] = 0x40;
    f_entry(&c);
    check(c.x[0] == 0x41, "the original's word: the body runs (0x40 -> 0x41)");
    word = 0x14000002u;  // (b +8: the mod's; the words after are 0, nop after nop)
    put(&word);
    memset(&g_dispatch, 0, sizeof g_dispatch);
    c = fresh(), c.x[0] = 0x40, c.x[30] = 0xABC;
    site_call(f_entry, &c);
    check(g_dispatch.n == 1 && g_dispatch.pc == CODE + 8 && c.x[30] == 0xABC,
          "the mod's b: the runtime's codemod_enter -> rt_dispatch (%#llx), the body doesn't run",
          (unsigned long long)g_dispatch.pc);
    word = 0xA9BF7BFDu;
    put(&word);
    c = fresh(), c.x[0] = 0x40;
    f_entry(&c);
    check(c.x[0] == 0x41, "back to the original's word: the body again");
    // the mid site (the instruction after the entry site's: a site is one per address): its original's word (a b to the
    // lifted code's next call), then the mod's (a nop, then a b out of the function)
    codemod_register_site(MID_CODE, 0x14000000u, CODEMOD_SITE_MID, NULL, "main");
    check(codemod_site_original(MID_CODE) == NULL, "the mid site: no body (the lifted code goes on)");
    word = 0x14000000u;
    put_at(1, &word);
    memset(&g_dispatch, 0, sizeof g_dispatch);
    c = fresh(), c.x[0] = 0;
    f_mid(&c);
    check(g_dispatch.n == 1 && g_dispatch.pc == MID_CODE + 8 && c.x[0] == 0x10,
          "the mid site's original b: to A+8, on at A+4");
    word = 0xD503201Fu;  // (nop)
    put_at(1, &word);
    memset(&g_dispatch, 0, sizeof g_dispatch);
    c = fresh(), c.x[0] = 0;
    f_mid(&c);
    check(g_dispatch.n == 0 && c.x[0] == 0x10, "the mod's nop: nothing, on at A+4");
    word = 0x14000002u;  // (b +8: out of the function, to the mod's code there)
    put_at(1, &word);
    memset(&g_dispatch, 0, sizeof g_dispatch);
    c = fresh(), c.x[0] = 0;
    int ran_on = site_call(f_mid, &c);
    check(g_dispatch.n == 1 && g_dispatch.pc == MID_CODE + 8 && ran_on == 0,
          "the mod's b: control left (A+8), the rest of the function didn't run");
    memset(g_code, 0, sizeof g_code);
    uc_mem_write(g_uc, TEST, g_code, sizeof g_code);
}

int main(void) {
    write(2, "\n== runtime/codemod_sites.c\n", 28);
    uc_setup();
    the_words();
    the_entry();
    the_sites();
    the_fatal(0x91000400u, 0);  // add x0, x0, #1: not a form a mid site's runtime runs
    the_fatal(0x8B010000u, 1);  // add x0, x0, x1: an entry site's common word, but not a B or the far form
    uc_close(g_uc);
    fprintf(stderr, "\n%s: %d check(s) ok, %d failed\n", g_fail ? "FAIL" : "PASS", g_nok, g_fail);
    return g_fail ? 1 : 0;
}
