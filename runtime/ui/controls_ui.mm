// Control remapping editor (runtime/input_bind.h), shared by the in-game menu's Controls tab (menu.mm) and the start
// screen's Controls page (launcher.mm): a table of Switch inputs with the controller button and the key bound to
// each. Select a binding, then press the new button / key (Esc or 5 s without a press cancels; a button already in
// use swaps over). Drawn in whichever ImGui context is current.
#include <SDL3/SDL.h>
#include <stdio.h>

#include "imgui.h"
#include "theme.h"
#include "i18n.h"
#include "option_rows.h"
#include <string>

extern "C" {
#include "../input_bind.h"
#include "../input_players.h"
#include "../settings.h"
}

static void cell(int dev, int slot, int fam, int cap_dev, int cap_slot, int ms_left) {
    char lbl[96];
    bool waiting = cap_dev == dev && cap_slot == slot;
    if (waiting) snprintf(lbl, sizeof lbl, "%s  %d##%d_%d", tr(dev == BIND_DEV_PAD ? "Press a button (or a key)..." : "Press a key or mouse button..."),
                          (ms_left + 999) / 1000, dev, slot);
    else snprintf(lbl, sizeof lbl, "%s##%d_%d", dev == BIND_DEV_PAD ? bind_pad_label(g_bind_pad[slot], fam) :
                                                 bind_key_label(g_bind_key[slot]), dev, slot);
    // changed from the default: light red text; waiting for the press: the accent; the same button / key on two inputs
    // (a hand-edited settings.ini): amber
    const int16_t *t = dev == BIND_DEV_PAD ? g_bind_pad : g_bind_key;
    int n = dev == BIND_DEV_PAD ? BIND_PAD_COUNT : BIND_KEY_COUNT, pushed = 0;
    bool dup = false;
    for (int i = 0; i < n; i++) dup |= i != slot && t[i] == t[slot] && t[slot] > (dev == BIND_DEV_PAD ? -1 : 0);
    if (waiting) { ImGui::PushStyleColor(ImGuiCol_Button, kAccentDeepV); pushed++; }
    else if (dup) { ImGui::PushStyleColor(ImGuiCol_Button, kWarnV); pushed++; }
    if (!bind_is_default_slot(dev, slot)) { ImGui::PushStyleColor(ImGuiCol_Text, kAccentSoftV); pushed++; }
    if (ImGui::Button(lbl, ImVec2(-FLT_MIN, 0))) {
        if (waiting) bind_capture_cancel();
        else bind_capture_begin(dev, slot);
    }
    ImGui::PopStyleColor(pushed);
    if (waiting && !ImGui::IsItemVisible()) ImGui::SetScrollHereY(0.5f);  // (a capture started by a test hook)
}

// The extra actions (shake, spin throw, screenshot): a controller button and a key each, "click, then press" as above
// (Delete / Backspace clears one). Their buttons and keys no longer also press the game button they're bound to.
extern "C" void controls_actions_draw(void) {
    int fam = bind_label_family();
    int cd, cs, ms;
    bind_capture_active(&cd, &cs, &ms);
    static int seen_serial = -1;
    static char msg[160];
    int rdev, rslot, rother, serial;
    int kind = bind_last_result(&rdev, &rslot, &rother, &serial);
    if (seen_serial < 0) seen_serial = serial;
    if (serial != seen_serial) {
        seen_serial = serial;
        if (rdev >= BIND_DEV_ACT_PAD && rslot >= 0) {
            int pv = *bind_action_pad(rslot), kv = *bind_action_key(rslot);
            const char *now = rdev == BIND_DEV_ACT_PAD ? (pv >= 0 ? bind_pad_label(pv, fam) : tr("None")) : (kv > 0 ? bind_key_label(kv) : tr("None"));
            if (kind == 1) snprintf(msg, sizeof msg, tr("%s is now %s."), tr(bind_action_name(rslot)), now), settings_save();
            else if (kind == 3) snprintf(msg, sizeof msg, tr("Cancelled: %s unchanged."), tr(bind_action_name(rslot)));
            else if (kind == 4) snprintf(msg, sizeof msg, tr("Nothing pressed: %s unchanged."), tr(bind_action_name(rslot)));
        }
    }
    if (msg[0]) ImGui::TextColored(kAccentSoftV, "%s", msg);
    if (!ImGui::BeginTable("##actions", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) return;
    ImGui::TableSetupColumn(tr("Action"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn(tr("Controller"), ImGuiTableColumnFlags_WidthStretch, 1.3f);
    ImGui::TableSetupColumn(tr("Keyboard"), ImGuiTableColumnFlags_WidthStretch, 1.3f);
    ImGui::TableHeadersRow();
    for (int act = 0; act < BIND_ACT_COUNT; act++) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr(bind_action_name(act)));
        for (int dev = BIND_DEV_ACT_PAD; dev <= BIND_DEV_ACT_KEY; dev++) {
            ImGui::TableNextColumn();
            bool waiting = cd == dev && cs == act;
            char lbl[96];
            int pv = *bind_action_pad(act), kv = *bind_action_key(act);
            if (waiting) snprintf(lbl, sizeof lbl, "%s  %d##a%d_%d", tr("Press a button or key (Delete clears)..."), (ms + 999) / 1000, dev, act);
            else snprintf(lbl, sizeof lbl, "%s##a%d_%d", dev == BIND_DEV_ACT_PAD ? (pv >= 0 ? bind_pad_label(pv, fam) : tr("None"))
                                                                            : (kv > 0 ? bind_key_label(kv) : tr("None")), dev, act);
            if (waiting) ImGui::PushStyleColor(ImGuiCol_Button, kAccentDeepV);
            if (ImGui::Button(lbl, ImVec2(-FLT_MIN, 0))) {
                if (waiting) bind_capture_cancel();
                else bind_capture_begin(dev, act);
            }
            if (waiting) ImGui::PopStyleColor();
        }
    }
    ImGui::EndTable();
}

extern "C" void controls_bindings_draw(float scale) {
    (void)scale;
    int fam = bind_label_family();
    static const char *const fam_name[] = {"Nintendo", "Xbox", "PlayStation"};
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    const char *pad_name = SDL_GetGamepadNameForID(input_primary_id());
    char line[200];
    if (n > 0) snprintf(line, sizeof line, tr("Controller: %s  (%s button names)"), pad_name ? pad_name : tr("connected"), fam_name[fam % 3]);
    else snprintf(line, sizeof line, tr("No controller connected  (%s button names shown)"), fam_name[fam % 3]);
    SDL_free(ids);
    ImGui::TextUnformatted(line);
    {
        uint32_t selected = input_p2_id();
        const char *name = selected ? SDL_GetGamepadNameForID(selected) : NULL;
        ImGui::BeginDisabled(!input_primary_id());
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr("Player 2 controller"));
        ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.45f);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##p2_controller", name ? name : tr("Not assigned"))) {
            if (ImGui::Selectable(tr("Not assigned"), !selected)) input_p2_assign(0);
            int count = 0;
            SDL_JoystickID *pads = SDL_GetGamepads(&count);
            for (int i = 0; i < count; i++) {
                if (pads[i] == input_primary_id()) continue;
                const char *label = SDL_GetGamepadNameForID(pads[i]);
                char item[256];
                snprintf(item, sizeof item, "%s##p2-%u", label ? label : "Controller", pads[i]);
                if (ImGui::Selectable(item, pads[i] == selected)) input_p2_assign(pads[i]);
            }
            SDL_free(pads);
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        ImGui::TextWrapped("%s", tr("Assign a second controller here for the game's two-player mode. Player 1 keeps the current controller "
                                   "and keyboard; player 2 uses this controller's buttons and sticks (no motion controls yet). "
                                   "Assignment lasts for this session."));
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", tr("Select a binding, then press the new button, key, mouse button or wheel. Esc (or 5 seconds) cancels. A button "
                                 "that's already in use is taken from the other input, which is left unassigned."));
    ImGui::PopTextWrapPos();

    int cd, cs, ms;
    bind_capture_active(&cd, &cs, &ms);
    // a finished capture: say what happened, keep larecomp.ini current
    static int seen_serial = -1;
    static char msg[200];
    int rdev, rslot, rother, serial;
    int kind = bind_last_result(&rdev, &rslot, &rother, &serial);
    if (seen_serial < 0) seen_serial = serial;
    if (serial != seen_serial && rdev < BIND_DEV_ACT_PAD) {  // (the extra actions' results: controls_actions_draw)
        seen_serial = serial;
        const char *now = rslot < 0 ? "" : rdev == BIND_DEV_PAD ? bind_pad_label(g_bind_pad[rslot], fam) : bind_key_label(g_bind_key[rslot]);
        if (kind == 5) snprintf(msg, sizeof msg, "%s", tr(rdev == BIND_DEV_PAD ? "Controller bindings reset to the defaults." : "Keyboard bindings reset to the defaults."));
        else if (kind == 1) snprintf(msg, sizeof msg, tr("%s is now %s."), bind_input_name(rslot), now);
        else if (kind == 2)
            snprintf(msg, sizeof msg, tr("%s is now %s; %s is now unassigned."), bind_input_name(rslot), now, bind_input_name(rother));
        else if (kind == 3) snprintf(msg, sizeof msg, tr("Cancelled: %s unchanged."), bind_input_name(rslot));
        else if (kind == 4) snprintf(msg, sizeof msg, tr("Nothing pressed: %s unchanged."), bind_input_name(rslot));
        if (kind == 1 || kind == 2 || kind == 5) settings_save();
    }
    if (msg[0]) ImGui::TextColored(kAccentSoftV, "%s", msg);

    if (ImGui::BeginTable("##binds", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn(tr("Switch"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn(tr("Controller"), ImGuiTableColumnFlags_WidthStretch, 1.3f);
        ImGui::TableSetupColumn(tr("Keyboard"), ImGuiTableColumnFlags_WidthStretch, 1.3f);
        ImGui::TableHeadersRow();
        // in the order a player thinks of them: face buttons, shoulders, Plus / Minus, d-pad, sticks
        static const int order[] = {BIND_A, BIND_B, BIND_X, BIND_Y, BIND_L, BIND_R, BIND_ZL, BIND_ZR, BIND_PLUS,
                                    BIND_MINUS, BIND_UP, BIND_DOWN, BIND_LEFT, BIND_RIGHT, BIND_LSTICK, BIND_RSTICK,
                                    BIND_LS_UP, BIND_LS_DOWN, BIND_LS_LEFT, BIND_LS_RIGHT, BIND_RS_UP, BIND_RS_DOWN,
                                    BIND_RS_LEFT, BIND_RS_RIGHT};
        for (int slot : order) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(bind_input_name(slot));
            ImGui::TableNextColumn();
            if (slot < BIND_PAD_COUNT) cell(BIND_DEV_PAD, slot, fam, cd, cs, ms);
            else ImGui::TextDisabled("%s", tr(slot < BIND_RS_UP ? "Left stick" : "Right stick"));
            ImGui::TableNextColumn();
            cell(BIND_DEV_KEY, slot, fam, cd, cs, ms);
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(bind_is_default(BIND_DEV_PAD));
    if (ImGui::Button(tr("Reset controller to defaults"))) { bind_capture_cancel(); bind_reset(BIND_DEV_PAD); }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(bind_is_default(BIND_DEV_KEY));
    if (ImGui::Button(tr("Reset keyboard to defaults"))) { bind_capture_cancel(); bind_reset(BIND_DEV_KEY); }
    ImGui::EndDisabled();
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", tr("Bindings apply to the game only. Menus keep a fixed layout (A / Cross or Enter selects, "
                                 "B / Circle or Esc goes back), and the in-game menu always opens with F1 or Esc, or "
                                 "the controller's Back + Start held together, or its Home / Guide button - so this page "
                                 "can't be locked out. The game's button icons follow the controller bindings."));
    ImGui::PopTextWrapPos();
}

// ---- The in-game menu's Controls tab (owner 2026-12-06, after the mockup "controls-list.html"): option rows, one per
// Switch input, with the controller's button and the key / mouse button bound to it as Kenney's pictures (runtime/ui/
// prompts, CC0). Left / right choose the controller or the keyboard, A or a click changes it: the next press is taken.
extern "C" bool input_pad_is_deck(void);  // (runtime/hle/input.c)

// the picture of a controller button (PADB value; SDL names them by position), for the pad family (0 Nintendo, 1 Xbox,
// 2 PlayStation) or the Steam Deck; NULL: none (its name is shown in a key cap)
static const char *pad_png(int host, int fam, bool deck) {
    static const char *const ps[PADB_HOST_COUNT] = {
        "playstation_button_color_cross", "playstation_button_color_circle", "playstation_button_color_square",
        "playstation_button_color_triangle", "playstation5_button_create", NULL, "playstation5_button_options",
        "playstation_button_l3", "playstation_button_r3", "playstation_trigger_l1", "playstation_trigger_r1",
        "playstation_dpad_up", "playstation_dpad_down", "playstation_dpad_left", "playstation_dpad_right",
        "playstation5_button_mute", NULL, NULL, NULL, NULL, "playstation5_touchpad", NULL, NULL, NULL, NULL, NULL,
        "playstation_trigger_l2", "playstation_trigger_r2"};
    static const char *const xb[PADB_HOST_COUNT] = {
        "xbox_button_color_a", "xbox_button_color_b", "xbox_button_color_x", "xbox_button_color_y", "xbox_button_view",
        "xbox_guide", "xbox_button_menu", "xbox_stick_l_press", "xbox_stick_r_press", "xbox_lb", "xbox_rb",
        "xbox_dpad_up", "xbox_dpad_down", "xbox_dpad_left", "xbox_dpad_right", "xbox_button_share",
        "xbox_elite_paddle_top_right", "xbox_elite_paddle_top_left", "xbox_elite_paddle_bottom_right",
        "xbox_elite_paddle_bottom_left", NULL, NULL, NULL, NULL, NULL, NULL, "xbox_lt", "xbox_rt"};
    static const char *const sd[PADB_HOST_COUNT] = {
        "steamdeck_button_a", "steamdeck_button_b", "steamdeck_button_x", "steamdeck_button_y", "steamdeck_button_view",
        "steamdeck_button_guide", "steamdeck_button_options", "steamdeck_stick_l_press", "steamdeck_stick_r_press",
        "steamdeck_button_l1", "steamdeck_button_r1", "steamdeck_dpad_up", "steamdeck_dpad_down", "steamdeck_dpad_left",
        "steamdeck_dpad_right", "steamdeck_button_quickaccess", "steamdeck_button_r4", "steamdeck_button_l4",
        "steamdeck_button_r5", "steamdeck_button_l5", NULL, NULL, NULL, NULL, NULL, NULL, "steamdeck_button_l2",
        "steamdeck_button_r2"};
    static const char *const ns[PADB_HOST_COUNT] = {
        "switch_button_b", "switch_button_a", "switch_button_y", "switch_button_x", "switch_button_minus",
        "switch_button_home", "switch_button_plus", "switch_stick_l_press", "switch_stick_r_press", "switch_button_l",
        "switch_button_r", "switch_dpad_up", "switch_dpad_down", "switch_dpad_left", "switch_dpad_right", NULL, NULL,
        NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, "switch_button_zl", "switch_button_zr"};
    if (host < 0 || host >= PADB_HOST_COUNT) return NULL;
    return deck ? sd[host] : fam == 1 ? xb[host] : fam == 2 ? ps[host] : ns[host];
}
// a stick direction (the keyboard's rows of a stick): the controller's own stick
static const char *stick_png(int slot, int fam, bool deck) {
    static char buf[64];
    static const char *const dir[] = {"up", "down", "left", "right"};
    int k = slot - BIND_LS_UP;
    snprintf(buf, sizeof buf, "%s_stick_%c_%s", deck ? "steamdeck" : fam == 1 ? "xbox" : fam == 2 ? "playstation" : "switch",
             k < 4 ? 'l' : 'r', dir[k & 3]);
    return buf;
}
// the picture of a key or mouse button (scancode / BIND_MOUSE_*); NULL: none
static const char *key_png(int code) {
    static char buf[64];
    switch (code) {
    case BIND_MOUSE_LEFT: return "mouse_left";
    case BIND_MOUSE_MIDDLE: return "mouse_scroll";
    case BIND_MOUSE_RIGHT: return "mouse_right";
    case BIND_MOUSE_X1: return "mouse_side_back";
    case BIND_MOUSE_X2: return "mouse_side_forward";
    case BIND_WHEEL_UP: return "mouse_scroll_up";
    case BIND_WHEEL_DOWN: return "mouse_scroll_down";
    }
    if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) { snprintf(buf, sizeof buf, "keyboard_%c", 'a' + code - SDL_SCANCODE_A); return buf; }
    if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_0) { snprintf(buf, sizeof buf, "keyboard_%d", (code - SDL_SCANCODE_1 + 1) % 10); return buf; }
    if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12) { snprintf(buf, sizeof buf, "keyboard_f%d", code - SDL_SCANCODE_F1 + 1); return buf; }
    switch (code) {
    case SDL_SCANCODE_RETURN: return "keyboard_enter";
    case SDL_SCANCODE_ESCAPE: return "keyboard_escape";
    case SDL_SCANCODE_BACKSPACE: return "keyboard_backspace";
    case SDL_SCANCODE_TAB: return "keyboard_tab";
    case SDL_SCANCODE_SPACE: return "keyboard_space";
    case SDL_SCANCODE_MINUS: return "keyboard_minus";
    case SDL_SCANCODE_EQUALS: return "keyboard_equals";
    case SDL_SCANCODE_LEFTBRACKET: return "keyboard_bracket_open";
    case SDL_SCANCODE_RIGHTBRACKET: return "keyboard_bracket_close";
    case SDL_SCANCODE_BACKSLASH: return "keyboard_slash_back";
    case SDL_SCANCODE_SEMICOLON: return "keyboard_semicolon";
    case SDL_SCANCODE_APOSTROPHE: return "keyboard_apostrophe";
    case SDL_SCANCODE_GRAVE: return "keyboard_tilde";
    case SDL_SCANCODE_COMMA: return "keyboard_comma";
    case SDL_SCANCODE_PERIOD: return "keyboard_period";
    case SDL_SCANCODE_SLASH: return "keyboard_slash_forward";
    case SDL_SCANCODE_CAPSLOCK: return "keyboard_capslock";
    case SDL_SCANCODE_PRINTSCREEN: return "keyboard_printscreen";
    case SDL_SCANCODE_SCROLLLOCK: return "keyboard_scroll_lock";
    case SDL_SCANCODE_PAUSE: return "keyboard_pause";
    case SDL_SCANCODE_INSERT: return "keyboard_insert";
    case SDL_SCANCODE_HOME: return "keyboard_home";
    case SDL_SCANCODE_PAGEUP: return "keyboard_page_up";
    case SDL_SCANCODE_DELETE: return "keyboard_delete";
    case SDL_SCANCODE_END: return "keyboard_end";
    case SDL_SCANCODE_PAGEDOWN: return "keyboard_page_down";
    case SDL_SCANCODE_RIGHT: return "keyboard_arrow_right";
    case SDL_SCANCODE_LEFT: return "keyboard_arrow_left";
    case SDL_SCANCODE_DOWN: return "keyboard_arrow_down";
    case SDL_SCANCODE_UP: return "keyboard_arrow_up";
    case SDL_SCANCODE_NUMLOCKCLEAR: return "keyboard_numlock";
    case SDL_SCANCODE_KP_ENTER: return "keyboard_numpad_enter";
    case SDL_SCANCODE_KP_PLUS: return "keyboard_numpad_plus";
    case SDL_SCANCODE_KP_MULTIPLY: return "keyboard_asterisk";
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return "keyboard_ctrl";
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return "keyboard_shift";
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: return "keyboard_alt";
    case SDL_SCANCODE_LGUI: case SDL_SCANCODE_RGUI: return "keyboard_win";
    }
    return NULL;
}

static int g_cap_dev = -1, g_cap_slot = -1, g_cap_ms;  // (this frame's capture: drawn in its slot)
static void bind_slot_draw(ImDrawList *dl, ImVec2 a, ImVec2 b, int which, void *ud) {
    int slot = (int)(intptr_t)ud, fam = bind_label_family();
    bool deck = input_pad_is_deck();
    float u = ov_unit(), h = 19 * u, cx = (a.x + b.x) * 0.5f, cy = (a.y + b.y) * 0.5f;
    if (which == 2) {  // after the name: the Switch's button, as a reference (owner 2026-12-06)
        static const char *const sw[BIND_KEY_COUNT] = {
            "switch_button_a", "switch_button_b", "switch_button_x", "switch_button_y", "switch_stick_l_press",
            "switch_stick_r_press", "switch_button_l", "switch_button_r", "switch_button_zl", "switch_button_zr",
            "switch_button_plus", "switch_button_minus", "switch_dpad_left", "switch_dpad_up", "switch_dpad_right",
            "switch_dpad_down", "switch_stick_l_up", "switch_stick_l_down", "switch_stick_l_left", "switch_stick_l_right",
            "switch_stick_r_up", "switch_stick_r_down", "switch_stick_r_left", "switch_stick_r_right"};
        float sh = 13 * u;  // (the label's text size, owner 2026-12-06)
        if (slot >= 0 && slot < BIND_KEY_COUNT && b.x - a.x >= menu_prompt_png(NULL, ImVec2(0, 0), sh, sw[slot]))
            menu_prompt_png(dl, ImVec2(a.x, cy - sh * 0.5f), sh, sw[slot]);
        return;
    }
    int dev = which ? BIND_DEV_KEY : BIND_DEV_PAD;
    ImFont *f = ImGui::GetFont();
    if (g_cap_dev == dev && g_cap_slot == slot) {  // waiting for the press: what to do, and the seconds left
        char t[64];
        snprintf(t, sizeof t, "%s %d", tr(which ? "Press a key" : "Press a button"), (g_cap_ms + 999) / 1000);
        float fs = 12 * u, tw = f->CalcTextSizeA(fs, FLT_MAX, 0, t).x;
        if (tw > b.x - a.x) fs *= (b.x - a.x) / tw, tw = b.x - a.x;
        ov_text(dl, f, fs, ImVec2(cx - tw * 0.5f, cy - fs * 0.5f), ov_col(OV_ACCENT_BRIGHT), t);
        return;
    }
    const char *png, *label;
    ImU32 tint = IM_COL32_WHITE;
    if (which == 0 && slot >= BIND_PAD_COUNT) png = stick_png(slot, fam, deck), label = "", tint = IM_COL32(255, 255, 255, 110);
    else if (which == 0) png = pad_png(g_bind_pad[slot], fam, deck), label = bind_pad_label(g_bind_pad[slot], fam);
    else png = g_bind_key[slot] > 0 ? key_png(g_bind_key[slot]) : NULL, label = g_bind_key[slot] > 0 ? bind_key_label(g_bind_key[slot]) : "";
    if (!(which == 0 && slot >= BIND_PAD_COUNT) && (which ? g_bind_key[slot] <= 0 : g_bind_pad[slot] < 0)) {
        // unassigned (its button / key went to another input): a dim dash
        const char *t = "-";
        float fs = 15 * u, tw = f->CalcTextSizeA(fs, FLT_MAX, 0, t).x;
        ov_text(dl, f, fs, ImVec2(cx - tw * 0.5f, cy - fs * 0.55f), ov_col(122, 125, 130), t);
        png = NULL, label = "";
    }
    float w = menu_prompt_png(NULL, ImVec2(0, 0), h, png);
    if (w > 0) menu_prompt_png(dl, ImVec2(cx - w * 0.5f, cy - h * 0.5f), h, png, tint);
    else if (*label) {  // no picture: its name in a key cap
        float kw = ov_keycap(NULL, ImVec2(0, 0), label, u);
        ov_keycap(dl, ImVec2(cx - kw * 0.5f, cy - 8.5f * u), label, u);
    }
    if (!(which == 0 && slot >= BIND_PAD_COUNT) && !bind_is_default_slot(dev, slot))  // (changed: an orange dot)
        dl->AddCircleFilled(ImVec2(b.x - 5 * u, a.y + 8 * u), 2.5f * u, ov_col(OV_ACCENT));
}

extern "C" void controls_bind_rows(void) {
    int fam = bind_label_family();
    bind_capture_active(&g_cap_dev, &g_cap_slot, &g_cap_ms);
    // a finished change: keep settings.ini current
    static int seen_serial = -1;
    int rdev, rslot, rother, serial;
    int kind = bind_last_result(&rdev, &rslot, &rother, &serial);
    if (seen_serial < 0) seen_serial = serial;
    if (serial != seen_serial && rdev < BIND_DEV_ACT_PAD) {
        seen_serial = serial;
        if (kind == 1 || kind == 2 || kind == 5) settings_save();
    }
    opt_bind_legend("Controller", "Keyboard / Mouse");
    struct Group { const char *name; int slots[5]; };
    static const Group groups[] = {
        {"Buttons", {BIND_A, BIND_B, BIND_X, BIND_Y, -1}},
        {"Shoulders and triggers", {BIND_L, BIND_R, BIND_ZL, BIND_ZR, -1}},
        {"Plus and Minus", {BIND_PLUS, BIND_MINUS, -1}},
        {"D-pad", {BIND_UP, BIND_DOWN, BIND_LEFT, BIND_RIGHT, -1}},
        {"Left stick", {BIND_LSTICK, BIND_LS_UP, BIND_LS_DOWN, BIND_LS_LEFT, BIND_LS_RIGHT}},
        {"Right stick", {BIND_RSTICK, BIND_RS_UP, BIND_RS_DOWN, BIND_RS_LEFT, BIND_RS_RIGHT}},
    };
    static int side[BIND_KEY_COUNT];
    for (const Group &g : groups) {
        opt_section(g.name);
        for (int slot : g.slots) {
            if (slot < 0) break;
            bool stick = slot >= BIND_PAD_COUNT;
            int dk = bind_default(BIND_DEV_KEY, slot);
            std::string def = stick ? std::string(bind_key_label(dk))
                                    : std::string(bind_pad_label(bind_default(BIND_DEV_PAD, slot), fam)) + " / " + bind_key_label(dk);
            char desc[600];
            snprintf(desc, sizeof desc, "%s%s\n\n%s", tr("The Switch's "), tr(bind_input_name(slot)),
                     tr(stick ? "The controller's stick moves it; set a key for each direction here. Select the binding and "
                                "press A (or click it), then press the new key or mouse button. Esc, or 5 seconds without a "
                                "press, cancels. A key already in use is taken from the other input, which is left unassigned."
                              : "Left / right choose the controller or the keyboard; A (or a click) changes it: then press "
                                "the new button, key or mouse button. Esc, or 5 seconds without a press, cancels. A button "
                                "already in use is taken from the other input, which is left unassigned."));
            if (opt_bind(bind_input_name(slot), desc, def.c_str(), &side[slot], stick, bind_slot_draw, (void *)(intptr_t)slot)) {
                int dev = side[slot] ? BIND_DEV_KEY : BIND_DEV_PAD;
                if (g_cap_dev == dev && g_cap_slot == slot) bind_capture_cancel();
                else bind_capture_begin(dev, slot);
            }
        }
    }
    opt_section("Defaults");
    if (bind_is_default(BIND_DEV_PAD)) opt_disable_next();
    if (opt_action("Reset controller to defaults", "", "Every controller button back to its default.")) {
        bind_capture_cancel();
        bind_reset(BIND_DEV_PAD);
    }
    if (bind_is_default(BIND_DEV_KEY)) opt_disable_next();
    if (opt_action("Reset keyboard to defaults", "", "Every key and mouse button back to its default.")) {
        bind_capture_cancel();
        bind_reset(BIND_DEV_KEY);
    }
}
