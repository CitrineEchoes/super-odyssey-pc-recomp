// Offsets of nn::ro::detail::RoModule on aarch64, __RTLD_PAST_19XX__ not defined: the same field order and types as
// sys/hakkun/include/rtld/RoModule.h, checked by the compiler (offsetof / _Static_assert) for AArch64 and the host.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct RoModule {          // (the class's non-static data members, in order; a C struct has its layout)
    struct RoModule *next;
    struct RoModule *prev;
    union { const void *rel; const void *rela; uint64_t raw; } m_pPlt;
    union { const void *rel; const void *rela; } m_pDyn;
    uintptr_t m_Base;
    const void *m_pDynamicSection;
    bool m_IsPltRela;
    size_t m_PltRelSz;
    void (*m_pInit)(void);
    void (*m_pFini)(void);
    union { struct { uint32_t *m_pBuckets; uint32_t *m_pChains; };
            struct { uint64_t *m_pGnuBloomFilter; uint32_t m_GnuHashMaskwords; }; };
    const char *m_pStrTab;
    const void *m_pDynSym;
    size_t m_StrSz;
    uintptr_t *m_pGot;
    size_t m_DynRelaSz;
    size_t m_DynRelSz;
    size_t m_RelCount;
    size_t m_RelaCount;
    union { struct { size_t m_Symbols; size_t m_HashSize; };
            struct { uint64_t m_GnuHashShift2; uint32_t *m_pGnuHash; }; };
    void *got_stub_ptr;
    uint64_t _B8;
    uint8_t _C0[3];
    struct { bool _C3_0 : 1, _m_IsPltRela : 1, m_BindNow : 1, _C3_3 : 1, m_IsGnuHash : 1; };
    char m_Padding[0x40];
};
#define OFF(f) offsetof(struct RoModule, f)
_Static_assert(sizeof(void *) == 8, "aarch64");
_Static_assert(OFF(next) == 0x00 && OFF(prev) == 0x08, "next/prev");
_Static_assert(OFF(m_pPlt) == 0x10, "m_pPlt");
_Static_assert(OFF(m_pDyn) == 0x18, "m_pDyn");
_Static_assert(OFF(m_Base) == 0x20, "m_Base");
_Static_assert(OFF(m_pDynamicSection) == 0x28, "m_pDynamicSection");
_Static_assert(OFF(m_IsPltRela) == 0x30, "m_IsPltRela");
_Static_assert(OFF(m_PltRelSz) == 0x38, "m_PltRelSz");
_Static_assert(OFF(m_pInit) == 0x40, "m_pInit");
_Static_assert(OFF(m_pFini) == 0x48, "m_pFini");
_Static_assert(OFF(m_pBuckets) == 0x50 && OFF(m_pGnuBloomFilter) == 0x50, "buckets/bloom");
_Static_assert(OFF(m_pChains) == 0x58 && OFF(m_GnuHashMaskwords) == 0x58, "chains/maskwords");
_Static_assert(OFF(m_pStrTab) == 0x60, "m_pStrTab");
_Static_assert(OFF(m_pDynSym) == 0x68, "m_pDynSym");
_Static_assert(OFF(m_StrSz) == 0x70, "m_StrSz");
_Static_assert(OFF(m_pGot) == 0x78, "m_pGot");
_Static_assert(OFF(m_DynRelaSz) == 0x80, "m_DynRelaSz");
_Static_assert(OFF(m_DynRelSz) == 0x88, "m_DynRelSz");
_Static_assert(OFF(m_RelCount) == 0x90, "m_RelCount");
_Static_assert(OFF(m_RelaCount) == 0x98, "m_RelaCount");
_Static_assert(OFF(m_Symbols) == 0xA0 && OFF(m_GnuHashShift2) == 0xA0, "symbols/shift2");
_Static_assert(OFF(m_HashSize) == 0xA8 && OFF(m_pGnuHash) == 0xA8, "hashsize/gnuhash");
_Static_assert(OFF(got_stub_ptr) == 0xB0, "got_stub_ptr");
_Static_assert(OFF(_B8) == 0xB8, "_B8");
_Static_assert(OFF(_C0) == 0xC0, "_C0");
_Static_assert(OFF(m_Padding) == 0xC4, "padding");
_Static_assert(sizeof(struct RoModule) == 0x108, "sizeof RoModule");
int main(void) { return 0; }
