// Captain Toad: the tutorials' texts for the keyboard and mouse (owner 2026-12-08). The game's tutorials tell of the
// touch screen, the gyro and the right stick; with the keyboard / mouse icons shown and the mouse camera on (the left
// click touches at the pointer, a drag with the right button turns the camera, the mouse aims in first person -
// hle/input.c) these say so instead. Our own words only, written for these controls (no sentence of the game's is
// kept here); the game's texts are read from the player's own files at run time to know which one is being shown.
//
// The texts reach the layouts' text boxes through eui::TextBoxEx::doSetString_ (virtual: captain_toad.c hooks it):
// there a string is matched to a label by its contents - each listed label's text in every language the game has -
// and ours given instead, in Spanish or English (other languages: the game's text, its icons the keyboard's). The
// icons in ours are the font's own characters, drawn by nvn/kbprompts.c with the keyboard's icons: U+E121 (the
// console's picture) the left click, U+E0C2 (the right stick) the right button with the mouse camera on.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uchar.h>

#include "../rt.h"
#include "../romfs_read.h"
#include "../settings.h"

#define CLICK u""
#define RDRAG u""
// A page break: the messages' own tag (0x0E, group 0, type 4, no parameters), as the game's texts split their pages -
// a box shows one page at a time (owner 2026-12-08: the book's Pixel Toad text overflowed in one page)
#define PAGE u"\x0e" u"\x00" u"\x04" u"\x00"

typedef struct { const char *arc, *msbt, *label; const char16_t *es, *en; } Ours;  // (es / en NULL: hidden)
static const Ours k_ours[] = {
    {"SystemMessage", "GuideMessage", "TruckRide", u"Mueve el ratón para apuntar.", u"Move the mouse to aim."},
    {"SystemMessage", "GuideMessage", "LauncherNormalGuide", u"Mueve el ratón para apuntar.", u"Move the mouse to aim."},
    {"SystemMessage", "GuideMessage", "SubjectiveGuideA", CLICK u" Lanzar nabo", CLICK u" Throw turnip"},
    {"SystemMessage", "GuideMessage", "SubjectiveBazookaGuideA", CLICK u" Disparar nabo", CLICK u" Fire turnip"},
    {"SystemMessage", "GuideMessage", "TouchRotatePanelGuide", u"Mantén " CLICK u" sobre la llave\ny arrastra para girarla.",
     u"Hold " CLICK u" on the key\nand drag to turn it."},
    {"SystemMessage", "GuideMessage", "TouchRotatePanelGuide_Tabletop",
     u"Mantén " CLICK u" sobre la llave\ny arrastra para girarla.", u"Hold " CLICK u" on the key\nand drag to turn it."},
    {"SystemMessage", "GuideMessage", "CameraNormal", u"Mantén " RDRAG u" y arrastra\npara mirar alrededor.",
     u"Hold " RDRAG u" and drag\nto look around."},
    {"SystemMessage", "GuideMessage", "CameraTutorial", u"Mantén " RDRAG u" y arrastra\npara mirar alrededor.",
     u"Hold " RDRAG u" and drag\nto look around."},
    {"SystemMessage", "GuideMessage", "CameraTrickArt", u"Mantén " RDRAG u" y arrastra\npara mirar alrededor.",
     u"Hold " RDRAG u" and drag\nto look around."},
    {"SystemMessage", "GuideMessage", "GuideMessage_TouchReminder",
     u"Haz " CLICK u" sobre los enemigos para molestarlos\ny sobre algunos objetos para moverlos.",
     CLICK u" on enemies to bother them\nand on some objects to move them."},
    {"SystemMessage", "GuideMessage", "GuideMessage_TouchReminder_DualJoy",
     u"Haz " CLICK u" sobre los enemigos para molestarlos\ny sobre algunos objetos para moverlos.",
     CLICK u" on enemies to bother them\nand on some objects to move them."},
    // (the cursor's: point it at an object and press ZR, then a page on re-centring it - with the mouse the cursor is
    // under the pointer: that page left out, owner 2026-12-08)
    {"SystemMessage", "GuideMessage", "TouchPointer", u"Señala un objeto con el ratón y haz " CLICK u".",
     u"Point at an object with the mouse and " CLICK u"."},
    {"SystemMessage", "GuideMessage", "TouchHandheld", u"Haz " CLICK u" sobre los objetos para moverlos.",
     CLICK u" on objects to move them."},
    {"SystemMessage", "Amiibo", "AmiiboHideAndSeekTutorial",
     u"Toad pixelado está escondido en este nivel.\nBúscalo y haz " CLICK u" sobre él para atraparlo." PAGE
     u"En esta búsqueda no se guardan los objetos\nni las monedas que consigas.",
     u"Pixel Toad is hiding somewhere in this level.\nFind him and " CLICK u" on him to catch him." PAGE
     u"Items and coins you collect here aren't saved."},
    {"SystemMessage", "WindowMessage", "ShowTouchPage",
     u"Haz " CLICK u" sobre una página para pasarla,\no sobre su borde para ir directo a ella.",
     CLICK u" on a page to turn it,\nor on its edge to jump straight to it."},
    {"SystemMessage", "WindowMessage", "ShowTutorial2",
     u"Consejo: haz " CLICK u" sobre los enemigos para\nmolestarlos y sobre algunos objetos para moverlos.",
     u"Tip: " CLICK u" on enemies to bother them\nand on some objects to move them."},
    {"SystemMessage", "WindowMessage", "ShowTouchControls",
     u"Consejo: haz " CLICK u" sobre los enemigos para\nmolestarlos y sobre algunos objetos para moverlos.",
     u"Tip: " CLICK u" on enemies to bother them\nand on some objects to move them."},
    {"SystemMessage", "WindowMessage", "OpenPixelToad",
     u"¡Ya puedes jugar a las escondidas\ncon Toad pixelado! Haz " CLICK u" sobre\nsu icono para empezar.",
     u"You can now play hide-and-seek\nwith Pixel Toad! " CLICK u" on his icon to start."},
    {"LayoutMessage", "WindowConfirmGyro", "WindowConfirmGyro_GyroControl1",
     u"En la vagoneta, mueve el ratón\npara mirar alrededor.", u"On a minecart, move the mouse\nto look around."},
};
#define NOURS (int)(sizeof k_ours / sizeof *k_ours)

// The DualSense moving the cursor with its touchpad (owner 2026-12-09: the tutorials told of the gyro and the touch
// screen): a finger slid on it moves the cursor, pressing it touches there (as R2 / ZR), the turnip cannon and the
// minecart aim with it (hle/input.c input_ct_aim 2, captain_toad.c). TP, the console's picture, is drawn as the
// touchpad then (nvn/kbprompts.c ds_touchpad). Our own words, by k_ours' labels; one not listed: the game's text.
#define TP u"\ue121"
#define R2 u"\ue0a7"
#define R3 u"\ue0c5"
typedef struct { const char *label; const char16_t *es, *en; } Touchpad;
static const Touchpad k_touchpad[] = {
    {"TruckRide", u"Desliza el dedo por " TP u" para apuntar.", u"Slide a finger on " TP u" to aim."},
    {"LauncherNormalGuide", u"Desliza el dedo por " TP u" para apuntar.", u"Slide a finger on " TP u" to aim."},
    {"TouchRotatePanelGuide", u"Con el cursor sobre la llave, mantén " R2 u"\ny desliza el dedo por " TP u" para girarla.",
     u"With the cursor on the key, hold " R2 u"\nand slide a finger on " TP u" to turn it."},
    {"TouchRotatePanelGuide_Tabletop", u"Con el cursor sobre la llave, mantén " R2 u"\ny desliza el dedo por " TP u" para girarla.",
     u"With the cursor on the key, hold " R2 u"\nand slide a finger on " TP u" to turn it."},
    {"GuideMessage_TouchReminder", u"Lleva el cursor con " TP u" y presiónalo sobre los enemigos\npara molestarlos o sobre algunos objetos para moverlos.",
     u"Move the cursor with " TP u" and press it on enemies\nto bother them or on some objects to move them."},
    {"GuideMessage_TouchReminder_DualJoy", u"Lleva el cursor con " TP u" y presiónalo sobre los enemigos\npara molestarlos o sobre algunos objetos para moverlos.",
     u"Move the cursor with " TP u" and press it on enemies\nto bother them or on some objects to move them."},
    {"TouchPointer", u"Desliza el dedo por " TP u" para llevar el cursor\na un objeto y presiona " TP u" o " R2 u"." PAGE
     u"Si lo pierdes de vista, " R3 u" lo vuelve a poner\nen el centro de la pantalla.",
     u"Slide a finger on " TP u" to bring the cursor\nto an object, then press " TP u" or " R2 u"." PAGE
     u"Lost it? " R3 u" puts it back\nin the middle of the screen."},
    {"TouchHandheld", u"Lleva el cursor a un objeto con " TP u"\ny presiónalo para moverlo.",
     u"Bring the cursor to an object with " TP u"\nand press it to move the object."},
    {"AmiiboHideAndSeekTutorial",
     u"Toad pixelado está escondido en este nivel.\nBúscalo, pon el cursor sobre él y presiona " TP u"." PAGE
     u"En esta búsqueda no se guardan los objetos\nni las monedas que consigas.",
     u"Pixel Toad is hiding somewhere in this level.\nFind him, put the cursor on him and press " TP u"." PAGE
     u"Items and coins you collect here aren't saved."},
    {"ShowTouchPage", u"Pon el cursor sobre una página y presiona " TP u"\npara pasarla, o sobre su borde para ir a ella.",
     u"Put the cursor on a page and press " TP u"\nto turn it, or on its edge to jump to it."},
    {"ShowTutorial2", u"Consejo: lleva el cursor con " TP u" y presiónalo\nsobre los enemigos para molestarlos\no sobre algunos objetos para moverlos.",
     u"Tip: move the cursor with " TP u" and press it\non enemies to bother them\nor on some objects to move them."},
    {"ShowTouchControls", u"Consejo: lleva el cursor con " TP u" y presiónalo\nsobre los enemigos para molestarlos\no sobre algunos objetos para moverlos.",
     u"Tip: move the cursor with " TP u" and press it\non enemies to bother them\nor on some objects to move them."},
    {"OpenPixelToad", u"¡Ya puedes jugar a las escondidas\ncon Toad pixelado! Pon el cursor sobre\nsu icono y presiona " TP u" para empezar.",
     u"You can now play hide-and-seek\nwith Pixel Toad! Put the cursor on\nhis icon and press " TP u" to start."},
    {"WindowConfirmGyro_GyroControl1", u"En la vagoneta, desliza el dedo\npor " TP u" para apuntar.",
     u"On a minecart, slide a finger\non " TP u" to aim."},
};
static const Touchpad *touchpad_text(const char *label) {
    for (size_t i = 0; i < sizeof k_touchpad / sizeof *k_touchpad; i++)
        if (!strcmp(k_touchpad[i].label, label)) return &k_touchpad[i];
    return NULL;
}

// Texts changed with any icons, in every language: the title menu's VR button opens the options menu (owner
// 2026-12-09, hle/captain_toad.c vr_to_menu) - its label says so. Our own words, in each language's capitals or not
// as its other buttons are; a language not listed: English.
typedef struct { const char *arc, *msbt, *label; struct { const char *dir; const char16_t *text; } by[12]; } Always;
static const Always k_always[] = {
    {"LayoutMessage", "SeasonSelect", "SeasonSelect_ButtonVR",
     {{"USes", u"OPCIONES"}, {"EUes", u"OPCIONES"}, {"USen", u"OPTIONS"}, {"EUen", u"OPTIONS"}, {"USfr", u"OPTIONS"},
      {"EUfr", u"Options"}, {"EUde", u"Optionen"}, {"EUit", u"OPZIONI"}, {"EUnl", u"Opties"},
      {"JPja", u"\u30AA\u30D7\u30B7\u30E7\u30F3"}}},
};
#define NALWAYS (int)(sizeof k_always / sizeof *k_always)

// the game's languages, each with the language of ours it takes (0 Spanish, 1 English, -1 none: the game's text)
static const struct { const char *dir; int ours; } k_langs[] = {
    {"USes", 0}, {"EUes", 0}, {"USen", 1}, {"EUen", 1}, {"USfr", -1}, {"EUfr", -1}, {"EUde", -1}, {"EUit", -1},
    {"EUnl", -1}, {"EUru", -1}, {"JPja", -1}, {"KRko", -1}, {"CNzh", -1}, {"TWzh", -1},
};

typedef struct { uint64_t hash; uint16_t ours, lang; } Known;
static Known *g_known;
static int g_nknown, g_state;  // (0 not read yet, 1 read)

static void load(void);
// (to the end: a 0 outside a tag. A tag - 0x0E, group, type, its parameters' size in bytes, the parameters - holds
// 0s: stopping at the first one, every text beginning with a tag (a colour) had the same hash - the book's challenge
// line took the Pixel Toad text, owner 2026-12-08)
static uint64_t hash16(const uint16_t *s, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n && s[i];) {
        size_t k = s[i] == 0x0E && i + 3 < n ? 4 + s[i + 3] / 2u : 1;
        for (size_t j = 0; j < k && i < n; j++, i++) h = (h ^ s[i]) * 1099511628211ull;
    }
    return h;
}
static uint16_t r16(const uint8_t *p, bool le) { return le ? (uint16_t)(p[0] | p[1] << 8) : (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t r32(const uint8_t *p, bool le) {
    return le ? p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24 : (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

// label's text in an MSBT (LBL1: hash buckets of names and their indexes; TXT2: the texts, UTF-16): its hash, 0 none
static uint64_t msbt_text_hash(const uint8_t *d, size_t n, const char *label) {
    if (n < 0x20 || memcmp(d, "MsgStdBn", 8)) return 0;
    bool le = d[8] == 0xFF && d[9] == 0xFE;
    unsigned sections = r16(d + 0x0e, le);
    long index = -1;
    size_t p = 0x20, lab = strlen(label);
    const uint8_t *txt = NULL;
    size_t txt_n = 0;
    for (unsigned s = 0; s < sections && p + 16 <= n; s++) {
        uint32_t sz = r32(d + p + 4, le);
        const uint8_t *b = d + p + 16;
        if (p + 16 + sz > n) break;
        if (!memcmp(d + p, "LBL1", 4) && sz >= 4) {
            uint32_t buckets = r32(b, le);
            for (uint32_t k = 0; k < buckets && 4 + k * 8 + 8 <= sz && index < 0; k++) {
                uint32_t cnt = r32(b + 4 + k * 8, le), o = r32(b + 8 + k * 8, le);
                for (uint32_t j = 0; j < cnt && o < sz; j++) {
                    unsigned l = b[o];
                    if (o + 1 + l + 4 > sz) break;
                    if (l == lab && !memcmp(b + o + 1, label, l)) { index = (long)r32(b + o + 1 + l, le); break; }
                    o += 1 + l + 4;
                }
            }
        }
        if (!memcmp(d + p, "TXT2", 4)) txt = b, txt_n = sz;
        p = (p + 16 + sz + 15) & ~(size_t)15;
    }
    if (index < 0 || !txt || txt_n < 4 || (uint32_t)index >= r32(txt, le)) return 0;
    uint32_t count = r32(txt, le), o = r32(txt + 4 + index * 4, le);
    uint32_t end = (uint32_t)index + 1 < count ? r32(txt + 8 + index * 4, le) : (uint32_t)txt_n;
    if (o >= end || end > txt_n || !le) return 0;  // (the game's files are little-endian)
    return hash16((const uint16_t *)(txt + o), (end - o) / 2);
}

static int known_label(const uint16_t *s, size_t n) {
    if (!g_state) load();
    uint64_t h = hash16(s, n);
    for (int i = 0; i < g_nknown; i++)
        if (g_known[i].hash == h) return i;
    return -1;
}

static void load(void) {
    g_state = 1;
    char image[2048] = "extracted/romfs.bin";
    if (g_romfs_dir) {
        const char *slash = strrchr(g_romfs_dir, '/'), *back = strrchr(g_romfs_dir, '\\');
        if (back && (!slash || back > slash)) slash = back;
        if (slash) snprintf(image, sizeof image, "%.*s/romfs.bin", (int)(slash - g_romfs_dir), g_romfs_dir);
    }
    g_known = calloc((size_t)(NOURS + NALWAYS) * (sizeof k_langs / sizeof *k_langs), sizeof *g_known);
    if (!g_known) return;
    static const char *const arcs[] = {"SystemMessage", "LayoutMessage"};
    for (int l = 0; l < (int)(sizeof k_langs / sizeof *k_langs); l++)
        for (int a = 0; a < 2; a++) {
            char path[128], host[2300];
            snprintf(path, sizeof path, "LocalizedData/%s/MessageData/%s.szs", k_langs[l].dir, arcs[a]);
            size_t n = 0, dn = 0;
            uint8_t *raw = NULL;
            if (g_romfs_dir) {  // (a folder install: the file itself; else the RomFS image)
                snprintf(host, sizeof host, "%s/%s", g_romfs_dir, path);
                FILE *f = fopen(host, "rb");
                if (f) {
                    fseek(f, 0, SEEK_END);
                    long len = ftell(f);
                    fseek(f, 0, SEEK_SET);
                    raw = len > 0 ? malloc((size_t)len) : NULL;
                    if (raw && fread(raw, 1, (size_t)len, f) != (size_t)len) free(raw), raw = NULL;
                    n = raw ? (size_t)len : 0;
                    fclose(f);
                }
            }
            if (!raw) raw = romfs_read_file(image, path, &n);
            if (!raw) continue;
            uint8_t *d = yaz0_decode(raw, n, &dn);
            const uint8_t *arc = d ? d : raw;
            size_t an = d ? dn : n;
            for (int o = 0; o < NOURS; o++) {
                if (strcmp(k_ours[o].arc, arcs[a])) continue;
                char name[64];
                size_t mn = 0;
                snprintf(name, sizeof name, "%s.msbt", k_ours[o].msbt);
                const uint8_t *m = sarc_find(arc, an, name, &mn);
                uint64_t h = m ? msbt_text_hash(m, mn, k_ours[o].label) : 0;
                if (h) g_known[g_nknown++] = (Known){h, (uint16_t)o, (uint16_t)l};
            }
            for (int o = 0; o < NALWAYS; o++) {  // (k_always: ours numbered NOURS + o)
                if (strcmp(k_always[o].arc, arcs[a])) continue;
                char name[64];
                size_t mn = 0;
                snprintf(name, sizeof name, "%s.msbt", k_always[o].msbt);
                const uint8_t *m = sarc_find(arc, an, name, &mn);
                uint64_t h = m ? msbt_text_hash(m, mn, k_always[o].label) : 0;
                if (h) g_known[g_nknown++] = (Known){h, (uint16_t)(NOURS + o), (uint16_t)l};
            }
            free(d);
            free(raw);
        }
    LOG("[texts] the keyboard / mouse tutorials: %d of the game's texts known (%d labels)\n", g_nknown, NOURS);
}

// A tutorial's text not shown with the keyboard and mouse (true): the guide window doesn't appear for it
bool ct_text_hidden(const uint16_t *s) {
    extern int kbprompts_resolved(void);
    if (kbprompts_resolved() != PROMPTS_KEYBOARD || !s) return false;
    int i = known_label(s, 0x4000);
    if (i < 0 || g_known[i].ours >= NOURS || k_ours[g_known[i].ours].es) return false;
    static int nlog;
    if (nlog++ < 8) LOG("[texts] %s: not shown with the keyboard and mouse\n", k_ours[g_known[i].ours].label);
    return true;
}

// The text box's string s (n characters at most): ours instead (true), or the game's
bool ct_text_for_keyboard(const uint16_t *s, size_t n, const uint16_t **out, size_t *out_n) {
    extern int kbprompts_resolved(void);
    static int log_all = -1;
    if (log_all < 0) log_all = getenv("CTOAD_LOG_TEXTS") != NULL;
    if (!s) return false;
    if (!g_state) load();
    uint64_t h = hash16(s, n);
    for (int i = 0; i < g_nknown; i++) {  // (k_always: with any icons)
        if (g_known[i].hash != h || g_known[i].ours < NOURS) continue;
        const Always *a = &k_always[g_known[i].ours - NOURS];
        const char16_t *t = u"OPTIONS";
        for (int k = 0; k < 12 && a->by[k].dir; k++)
            if (!strcmp(a->by[k].dir, k_langs[g_known[i].lang].dir)) t = a->by[k].text;
        static int nlog;
        if (nlog++ < 4) LOG("[texts] %s (%s): ours\n", a->label, k_langs[g_known[i].lang].dir);
        size_t len = 0;
        while (t[len]) len++;
        *out = (const uint16_t *)t, *out_n = len;
        return true;
    }
    extern int input_ct_aim(void);
    bool kb = kbprompts_resolved() == PROMPTS_KEYBOARD;
    bool tp = !kb && kbprompts_resolved() == PROMPTS_PLAYSTATION && input_ct_aim() == 2;  // (the touchpad's: k_touchpad)
    if (!kb && !tp) return false;
    for (int i = 0; i < g_nknown; i++) {
        if (g_known[i].hash != h || g_known[i].ours >= NOURS) continue;
        const Ours *o = &k_ours[g_known[i].ours];
        int lang = k_langs[g_known[i].lang].ours;
        const char16_t *t = lang == 0 ? o->es : lang == 1 ? o->en : NULL;
        if (tp) {
            const Touchpad *k = touchpad_text(o->label);
            t = !k ? NULL : lang == 0 ? k->es : lang == 1 ? k->en : NULL;
        }
        static uint64_t logged[64];
        bool seen = false;
        for (int k = 0; k < 64 && logged[k] && !seen; k++) seen = logged[k] == h;
        if (!seen) {
            for (int k = 0; k < 64; k++) if (!logged[k]) { logged[k] = h; break; }
            LOG("[texts] %s (%s): %s\n", o->label, k_langs[g_known[i].lang].dir,
                !t ? "the game's" : tp ? "our touchpad text" : "our keyboard / mouse text");
        }
        if (!t) return false;
        size_t len = 0;
        while (t[len]) len += t[len] == 0x0E ? 4 + t[len + 3] / 2 : 1;  // (a tag: its 0s are not the end - PAGE)
        *out = (const uint16_t *)t, *out_n = len;
        return true;
    }
    if (log_all) {  // (CTOAD_LOG_TEXTS=1: a text box's string with an icon, not one of ours - which text is it)
        bool icon = false;
        for (size_t i = 0; i < n && s[i] && !icon; i++) icon = s[i] >= 0xE000 && s[i] <= 0xF8FF;
        if (icon) {
            char buf[256];
            size_t k = 0;
            for (size_t i = 0; i < n && s[i] && k + 8 < sizeof buf; i++)
                k += (size_t)snprintf(buf + k, sizeof buf - k, s[i] < 0x80 && s[i] >= 0x20 ? "%c" : "<%X>", s[i]);
            LOG("[texts] text box: %s\n", buf);
        }
    }
    return false;
}
