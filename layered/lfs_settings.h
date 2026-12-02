// A game's settings on screen, as Donor options shows them and as each direct program shows them before it starts its game:
// the donor (lfs_donor.h), the chosen title, the save slot, whether the game may replace its own installed copy, and whether the
// direct program asks at all. Each change is saved at once (/nx2/<game>/donor.cfg). After lfs_core.h, lfs_donor.h and
// lfs_screen.h; ns open, titles_read() done.
#pragma once
#pragma GCC diagnostic ignored "-Wunused-function"  // (each program uses some of these)

typedef struct {
    char folder[64], name[128];
    u64 title;
    int kind;
    DonorCfg cfg;
    u64 save, journal;  // (what the game's save asks for: direct.txt's second line, or the build's; 0 0 if not known)
    int aspace;         // (a 32-bit game's address space: direct.txt's third line; -1 if not known)
    u32 srs;            // (its system resource size: direct.txt's fourth line; 0 if none or not known)
} Game;

static char screen_mark = 'g';
static int enlarge_now(u64 donor, u64 need, u64 jneed, char *out, size_t size);  // (below: a title's save made larger)  // (the logo: 'g' in Donor options, 'p' in a direct program)
static PadState pad;
static u64 pressed(void) {
    padUpdate(&pad);
    return padGetButtonsDown(&pad);
}
static void touch_start(void);
static void pad_start(void) {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    padUpdate(&pad);  // (what is held as the program starts isn't taken as pressed)
    touch_start();
}

static char title_names[512][96];
static const char *title_name(u64 id) {
    for (int k = 0; k < lfs_n; k++)
        if (lfs_ids[k] == id) {
            if (!title_names[k][0]) {
                char n[256] = {0};
                name_of(id, n, sizeof n);
                if (n[0]) snprintf(title_names[k], sizeof title_names[k], "%.95s", n);
                else snprintf(title_names[k], sizeof title_names[k], "title %016llx", (unsigned long long)id);
            }
            return title_names[k];
        }
    static char other[40];
    snprintf(other, sizeof other, "title %016llx (not on this console)", (unsigned long long)id);
    return other;
}
static void mode_text(const Game *g, char *out, size_t size) {
    switch (g->cfg.mode) {
    case MODE_CURRENT: snprintf(out, size, "The title it is opened over"); break;
    case MODE_RANDOM: snprintf(out, size, "At random"); break;
    case MODE_TITLE: snprintf(out, size, "Always %s", title_name(g->cfg.title)); break;
    default: snprintf(out, size, "Automatic");
    }
}

// ---------------------------------------------------------------- choosing one title
typedef struct {
    u64 id;
    int state;  // 0 installed, 1 its card is in, 2 its card isn't in
    int self;
    int small;  // (its save is smaller than the game's asks for)
} Cand;
static Cand cands[256];
static int n_cands;
static void read_cands(const Game *g) {
    n_cands = 0;
    lfs_aspace = g->aspace, lfs_srs = g->cfg.whole ? 0 : g->srs;  // (Whole RomFS: the modified kaiHEN gives its own size)
    lfs_bits_swap = g->kind == 4 && hen_serves_npdm();  // (a 64-bit title made 32-bit by its main.npdm: lfs_donor.h)
    lfs_self = g->title, lfs_by_hand = 1;  // (this list is for choosing one by hand)
    for (int pass = 0; pass < (g->kind == 3 || g->kind == 4 ? 2 : 1); pass++)
        for (int k = 0; k < lfs_n && n_cands < 256; k++) {
            const u64 d = lfs_ids[k];
            if (!listed(d) || !of_kind(g->kind, d, pass == 0)) continue;
            int dup = 0;
            for (int j = 0; j < n_cands; j++) dup |= cands[j].id == d;
            if (dup) continue;
            cands[n_cands].id = d, cands[n_cands].state = !usable(d) ? 2 : on_card(d) ? 1 : 0;
            cands[n_cands].self = folder_of(d) == folder_of(g->title);
            cands[n_cands].small = !cands[n_cands].self && !save_fits(d, g->save, g->journal);
            n_cands++;
        }
}
static void pick_title(Game *g) {
    read_cands(g);
    int at = 0, top = 0;
    for (int k = 0; k < n_cands; k++)
        if (cands[k].id == g->cfg.title) at = k;
    for (;;) {
        if (!appletMainLoop()) return;
        const u64 b = pressed();
        if (b & HidNpadButton_B) return;
        if (n_cands && (b & HidNpadButton_AnyUp)) at = (at + n_cands - 1) % n_cands;
        if (n_cands && (b & HidNpadButton_AnyDown)) at = (at + 1) % n_cands;
        if (n_cands && (b & HidNpadButton_Y) && cands[at].small) {
            static char done[600];
            enlarge_now(cands[at].id, g->save, g->journal, done, sizeof done);
            cands[at].small = !save_fits(cands[at].id, g->save, g->journal);
        }
        if (n_cands && (b & HidNpadButton_A)) {
            g->cfg.mode = MODE_TITLE, g->cfg.title = cands[at].id;
            if (cands[at].self) g->cfg.self = 1;  // (chosen on purpose: allowed)
            cfg_write(g->folder, &g->cfg);
            return;
        }
        header(screen_mark, "Choose a title", g->name, NULL);
        text(48, 116, kind_rule(g->kind), 2, C_DIM, 0);
        if (!n_cands) text_wrap(48, 170, "This console lists no title of that kind. Insert such a game card and start it once from "
                                "HOME, or install such a game; then it shows here.", 2, C_TEXT, 96, 32);
        const int rows = 7;
        if (at < top) top = at;
        if (at >= top + rows) top = at - rows + 1;
        int y = 150;
        for (int k = top; k < n_cands && k < top + rows; k++, y += 64) {
            const Cand *c = &cands[k];
            round_box(48, y, W - 96, 56, 12, k == at ? C_CARD_HI : C_CARD);
            if (k == at) fill(48, y + 10, 6, 36, C_ACCENT);
            text(72, y + 9, title_name(c->id), 2, C_TEXT, 70);
            char s[160];
            snprintf(s, sizeof s, "%s%s  -  %s%s%s", kind_of_title(c->id),
                     g->kind == 4 && !c->self && bits_unknown(c->id) ? ", 32-bit? can't tell" : "", c->small ? "SAVE TOO SMALL  -  " : "",
                     c->state == 0 ? "installed" : c->state == 1 ? "game card, in" : "not here now: card not in, or not downloaded (it will be asked for)",
                     c->self ? "  -  the game itself" : "");
            text(72, y + 32, s, 2, c->state == 2 || c->small ? C_WARN : C_DIM, 0);
            if (c->id == g->cfg.title && g->cfg.mode == MODE_TITLE) text(W - 160, y + 20, "chosen", 2, C_ACCENT, 0);
        }
        if (n_cands > rows) {
            char s[40];
            snprintf(s, sizeof s, "%d of %d", at + 1, n_cands);
            text(W - 48 - text_w(s, 2), 116, s, 2, C_DIM, 0);
        }
        footer(n_cands && cands[at].small ? "A  Choose      Y  Enlarge its save      B  Back      Up/Down  Move"
                                          : "A  Choose      B  Back      Up/Down  Move");
        present();
    }
}

// ---------------------------------------------------------------- a title's save made larger (Y, where it is too small)
// The title's save of each user, copied to the card first (.donor-saves/<title>/before-enlarge/<user>/; a copy that isn't whole
// leaves that user's save as it is), then made as large as the game asks (data and journal; never smaller: fsp-srv
// ExtendSaveDataFileSystem, tried on the console with a title's save, 2026-11-28). A user with no save of the title yet gets one
// when the game first saves, of the title's own size. What happened goes in `out`; returns how many couldn't be.
static u64 enlarge_target;  // (a title to offer it for, set by the direct program when it warned of it)
// (how the game's save size is known, set by the direct program: 0 from control data, 1 taken from its saves on the card, 2 not
// known at all; shown with Start)
static int lfs_save_note;
static int enlarge_saves(u64 donor, u64 need, u64 jneed, char *out, size_t size) {
    static FsSaveDataInfo users[16];
    const int n = donor_saves(donor, users, 16);
    need = (need + 0x3fff) & ~0x3fffull, jneed = (jneed + 0x3fff) & ~0x3fffull;
    char top[160];
    snprintf(top, sizeof top, ROOT "/.donor-saves/%016llx", (unsigned long long)folder_of(donor));
    mkdir(ROOT, 0777), mkdir(ROOT "/.donor-saves", 0777), mkdir(top, 0777);
    strcat(top, "/before-enlarge");
    mkdir(top, 0777);
    int done = 0, bad = 0, already = 0;
    for (int k = 0; k < n; k++) {
        FsSaveDataExtraData x;
        memset(&x, 0, sizeof x);
        if (R_FAILED(fsReadSaveDataFileSystemExtraDataBySaveDataSpaceId(&x, sizeof x, FsSaveDataSpaceId_User, users[k].save_data_id)) || !x.data_size) {
            say("enlarge: a user's save sizes can't be read: left as it is\n"), bad++;
            continue;
        }
        const u64 d = (u64)x.data_size > need ? (u64)x.data_size : need, j = (u64)x.journal_size > jneed ? (u64)x.journal_size : jneed;
        if (d == (u64)x.data_size && j == (u64)x.journal_size) {
            already++;
            continue;
        }
        char copy[256];
        user_dir(copy, sizeof copy, top, &users[k]);
        rm_tree(copy);
        FsFileSystem fs;
        copy_errors = 0;
        if (R_FAILED(open_save(&users[k], 0, &fs))) copy_errors++;
        else copy_dir(&fs, "/", copy, 0), fsFsClose(&fs);
        if (copy_errors) {
            say("enlarge: a user's save couldn't be copied whole first: left as it is\n"), bad++;
            continue;
        }
        const Result rc = fsExtendSaveDataFileSystem(FsSaveDataSpaceId_User, users[k].save_data_id, (s64)d, (s64)j);
        FsSaveDataExtraData y;
        memset(&y, 0, sizeof y);
        fsReadSaveDataFileSystemExtraDataBySaveDataSpaceId(&y, sizeof y, FsSaveDataSpaceId_User, users[k].save_data_id);
        say("enlarge %016llx: %lld/%lld KB -> %lld/%lld KB: %x (now %lld/%lld KB)\n", (unsigned long long)donor, (long long)(x.data_size >> 10),
            (long long)(x.journal_size >> 10), (long long)(d >> 10), (long long)(j >> 10), rc, (long long)(y.data_size >> 10), (long long)(y.journal_size >> 10));
        if (R_FAILED(rc) || (u64)y.data_size < d || (u64)y.journal_size < j) bad++;
        else done++;
    }
    fits_forget();
    snprintf(out, size, "%s save: %d user(s) enlarged to %llu KB (journal %llu KB)%s%s. %s", title_name(donor), done,
             (unsigned long long)(need >> 10), (unsigned long long)(jneed >> 10), already ? ", the others were large enough" : "",
             bad ? "; SOME COULDN'T BE (see the log)" : "", done ? "The copies taken first are in /nx2/.donor-saves/<title>/before-enlarge/." : "");
    return bad;
}
// The question first, in red: what it does, what can go wrong, and whether the user really agrees. X yes (not A, so a press meant
// for something else doesn't say yes), B no.
static int enlarge_asked(u64 donor, u64 need, u64 jneed) {
    u64 s = 0, j = 0;
    save_sizes(donor, &s, &j);
    for (;;) {
        if (!appletMainLoop()) return 0;
        const u64 b = pressed();
        if (b & (HidNpadButton_B | HidNpadButton_Plus)) return 0;
        if (b & HidNpadButton_X) return 1;
        header('!', "Enlarge a title's save?", title_name(donor), NULL);
        round_box(92, 124, W - 184, 496, 18, C_BAD);
        round_box(96, 128, W - 192, 488, 16, rgb(60, 16, 18));
        text_mid(W / 2, 150, "IMPORTANT: READ THIS BEFORE YOU SAY YES", 3, C_BAD);
        char t[700];
        snprintf(t, sizeof t, "The save of each user of %s goes from %llu KB (journal %llu KB) to %llu KB (journal %llu KB), %s",
                 title_name(donor), (unsigned long long)(s >> 10), (unsigned long long)(j >> 10), (unsigned long long)(need >> 10),
                 (unsigned long long)(jneed >> 10),
                 lfs_save_note == 1 ? "as taken from the game's saves on the card (its dump says nothing of it)."
                 : lfs_save_note == 2 ? "a size most games fit in: this game's own isn't known, so it may need more, or less."
                 : "as the game asks.");
        int y = text_wrap(132, 200, t, 2, C_TEXT, 84, 30) + 14;
        y = text_wrap(132, y, "This writes to the console's own save system, and it can't be undone: a save can't be made smaller again. "
                      "If it goes wrong (the console turned off, the card taken out, an error), that title's save can be damaged or "
                      "lost, and in the worst case the console's storage of saves. It was tried on a few saves only. A copy of each save "
                      "is made to the card first, but nothing more protects them.", 2, rgb(255, 190, 190), 84, 30) + 14;
        text_wrap(132, y, "Do you really agree to this, at your own risk?", 2, C_TEXT, 84, 30);
        footer("X  Yes, I understand the risk: enlarge it      B  No");
        present();
    }
}
static int enlarge_now(u64 donor, u64 need, u64 jneed, char *out, size_t size) {
    if (!enlarge_asked(donor, need, jneed)) return -1;
    header('!', "Enlarging the save...", title_name(donor), NULL);
    text_mid(W / 2, 340, "Copying each save to the card, then enlarging it. Don't turn the console off.", 2, C_WARN);
    present();
    appletBeginBlockingHomeButton(0);
    const int bad = enlarge_saves(donor, need, jneed, out, size);
    appletEndBlockingHomeButton();
    return bad;
}

// ---------------------------------------------------------------- a game's settings
static const char *const mode_help[] = {
    "The title the homebrew menu is opened over, when it is of the right kind (the game itself too, if allowed); else "
    "another title of that kind that can start now; the game itself last. If none can start, a known game card of the kind is "
    "set up and asked for.",
    "Always the title the homebrew menu is opened over. If it isn't of the right kind, a message says so and nothing is moved.",
    "Any title of the right kind that can start now, picked anew each time the game is started.",
    "Always the chosen title. If it is on a game card that isn't in, the game is set up in its place all the same and a message "
    "asks for the card: then close this title and open that one.",
};
static const char *const mode_short[] = {"Automatic", "The title it is opened over", "At random", "One title"};
// whether the game is to run in place of itself (its installed copy), as far as the settings tell before a title is taken: the
// chosen title is the game; or, in the modes that take it first (automatic, and the title it is opened over), the title the
// program was opened over is, and the game may be its own donor. Not told for "at random" (any title of the kind)
static int runs_as_itself(const Game *g) {
    const u64 same = 0x00FFFFFFFFFFF000ull;  // (the same game: its 01 and 04 ids, and its update, alike)
    if (g->cfg.mode == MODE_TITLE) return g->cfg.title && !((g->cfg.title ^ g->title) & same);
    if (g->cfg.mode == MODE_AUTO || g->cfg.mode == MODE_CURRENT) return g->cfg.self && lfs_host && !((lfs_host ^ g->title) & same);
    return 0;
}
// the title the game would run in place of, as far as the settings tell before it starts: the chosen one, or the one the program
// was opened over when it is of the right kind (automatic and "the title it is opened over" take it first); 0 when it is picked
// as the game starts (at random, or another title)
static u64 predicted_donor(const Game *g) {
    if (g->cfg.mode == MODE_TITLE) return g->cfg.title;
    if ((g->cfg.mode == MODE_AUTO || g->cfg.mode == MODE_CURRENT) && lfs_host && of_kind(g->kind, lfs_host, 0) &&
        (g->cfg.self || ((lfs_host ^ g->title) & 0x00FFFFFFFFFFF000ull)))
        return lfs_host;
    return 0;
}
// whether a slot has a save of any user on the card
static int slot_used(const Game *g, int slot) {
    char p[200];
    slot_dir(p, sizeof p, g->folder, slot);
    DIR *d = opendir(p);
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)))
        if (strlen(e->d_name) == 32) n++;
    closedir(d);
    return n;
}
// ---------------------------------------------------------------- a game's files: missing, or left in the old folder
// What a game needs on the card to start: its code's main module and its files, in /nx2/<game>/. The first one missing, or NULL.
static const char *game_missing(const char *game, char *out, size_t size) {
    snprintf(out, size, ROOT "/%s/exefs/main", game);
    if (!exists(out)) return out;
    snprintf(out, size, ROOT "/%s/romfs.bin", game);
    if (!exists(out)) return out;
    return NULL;
}
// What of a game an earlier version kept in /nx2-relink/<game>/ (before nx2-layered was its own tool), that /nx2/<game>/ hasn't.
static const char *const old_items[] = {"exefs", "romfs.bin", "save-lfs", "save-lfs-2", "save-lfs-3", "save-lfs-4", "save-lfs-5",
                                        "save-lfs-6", "save-lfs-7", "save-lfs-8", "save-lfs-9", "donor.cfg", "direct.txt"};
static int old_left(const char *game, char *list, size_t size) {
    int n = 0;
    if (list) list[0] = 0;
    for (size_t k = 0; k < sizeof old_items / sizeof *old_items; k++) {
        char from[300], to[300];
        snprintf(from, sizeof from, OLD_ROOT "/%s/%s", game, old_items[k]);
        snprintf(to, sizeof to, ROOT "/%s/%s", game, old_items[k]);
        if (!exists(from) || exists(to)) continue;
        if (list && strlen(list) + strlen(old_items[k]) + 3 < size) strcat(list, n ? ", " : ""), strcat(list, old_items[k]);
        n++;
    }
    return n;
}
// a game named by a state an earlier version left: its files are in a donor's place, to be put back first
static int old_busy(const char *game) {
    FILE *f = fopen(OLD_STATE, "r");
    if (!f) return 0;
    char g[64] = {0};
    const int got = fscanf(f, "%63s", g);
    fclose(f);
    return got == 1 && !strcmp(g, game);
}
// moved (renamed on the card: nothing copied); how many couldn't be
static int old_move(const char *game) {
    char from[300], to[300];
    mkdir(ROOT, 0777);
    snprintf(to, sizeof to, ROOT "/%s", game);
    mkdir(to, 0777);
    int bad = 0;
    for (size_t k = 0; k < sizeof old_items / sizeof *old_items; k++) {
        snprintf(from, sizeof from, OLD_ROOT "/%s/%s", game, old_items[k]);
        snprintf(to, sizeof to, ROOT "/%s/%s", game, old_items[k]);
        if (!exists(from) || exists(to)) continue;
        if (rename(from, to)) say("%s not moved to %s\n", from, to), bad++;
        else say("%s moved to %s\n", from, to);
    }
    return bad;
}
// A yes or no on a full screen: A yes, B no.
static int ask_yes(char mark_, const char *title, const char *body, const char *note, const char *yes, const char *no) {
    for (;;) {
        if (!appletMainLoop()) return 0;
        const u64 b = pressed();
        if (b & HidNpadButton_A) return 1;
        if (b & (HidNpadButton_B | HidNpadButton_Plus)) return 0;
        header(mark_, title, "nx2-layered - games started through kaiHEN's LayeredFS", NULL);
        round_box(96, 140, W - 192, 400, 18, C_CARD);
        int y = text_wrap(136, 170, body, 2, C_TEXT, 84, 32);
        if (note) text_wrap(136, y + 20, note, 2, C_WARN, 84, 32);
        char f[160];
        snprintf(f, sizeof f, "A  %s      B  %s", yes, no);
        footer(f);
        present();
    }
}

// ---- The touch screen, where the system lets this program have it (libnx's own call ends a program it is refused to; this
// asks the same of hid and only notes the answer, as nx2-flow does). A tap: a touch where there was none the frame before. ----
static int touch_ok, touch_was;
static void touch_start(void) {
    const u64 aruid = appletGetAppletResourceUserId();
    touch_ok = R_SUCCEEDED(serviceDispatchIn(hidGetServiceSession(), 11, aruid, .in_send_pid = true));  // (ActivateTouchScreen)
}
static int tapped(int *x, int *y) {
    if (!touch_ok) return 0;
    HidTouchScreenState st = {0};
    const int now = hidGetTouchScreenStates(&st, 1) && st.count > 0;
    const int tap = now && !touch_was;
    touch_was = now;
    if (tap) *x = (int)st.touches[0].x, *y = (int)st.touches[0].y;
    return tap;
}

// ---- A game's mods, as its settings show them ----
#define MODS_MOST 48
typedef struct {
    char name[64], about[160];
    int on, files, code;
    int shares;          // (files the same as another mod's that is turned on: one of the two is used)
    char with[120];      // (which ones)
} ModInfo;
static ModInfo mod_list[MODS_MOST];
static int mod_n;
static u64 *mod_hashes;
static u8 *mod_owner;
static int mod_hash_n, mod_hash_cap;
static int mod_cur;  // (the mod being listed)
static u64 path_hash(const char *s) {
    u64 h = 1469598103934665603ull;
    for (; *s; s++) h = (h ^ (u8)*s) * 1099511628211ull;
    return h;
}
static void mod_count_file(const char *rel, void *ctx) {
    (void)ctx;
    const int romfs = !strncmp(rel, "romfs/", 6), exefs = !strncmp(rel, "exefs/", 6) && !strchr(rel + 6, '/');
    if (!romfs && !exefs) return;
    mod_list[mod_cur].files++;
    if (exefs) mod_list[mod_cur].code = 1;
    if (mod_hash_n == mod_hash_cap) {
        const int cap = mod_hash_cap ? mod_hash_cap * 2 : 1024;
        u64 *h = realloc(mod_hashes, sizeof *h * cap);
        u8 *o = h ? realloc(mod_owner, cap) : NULL;
        if (!h || !o) return;
        mod_hashes = h, mod_owner = o, mod_hash_cap = cap;
    }
    mod_hashes[mod_hash_n] = path_hash(rel), mod_owner[mod_hash_n] = (u8)mod_cur, mod_hash_n++;
}
// (which mods turned on have files the same as each other's: said on each)
static void mods_clashes(void) {
    static u16 pair[MODS_MOST][MODS_MOST];
    memset(pair, 0, sizeof pair);
    for (int a = 0; a < mod_hash_n; a++)
        for (int b = a + 1; b < mod_hash_n; b++)  // (a few thousand files at most: plain enough)
            if (mod_hashes[a] == mod_hashes[b] && mod_owner[a] != mod_owner[b] && pair[mod_owner[a]][mod_owner[b]] < 65535)
                pair[mod_owner[a]][mod_owner[b]]++, pair[mod_owner[b]][mod_owner[a]]++;
    for (int i = 0; i < mod_n; i++) {
        mod_list[i].shares = 0, mod_list[i].with[0] = 0;
        for (int j = 0; j < mod_n; j++) {
            if (j == i || !pair[i][j] || !mod_list[j].on) continue;
            mod_list[i].shares += pair[i][j];
            const size_t l = strlen(mod_list[i].with);
            snprintf(mod_list[i].with + l, sizeof mod_list[i].with - l, "%s%s", l ? ", " : "", mod_list[j].name);
        }
    }
}
// The folders of /nx2/<game>/mods, by name, with which are on (mods.cfg), their files and their clashes
static void mods_read(const char *game) {
    char home[200], dir[300];
    snprintf(home, sizeof home, ROOT "/%s", game), snprintf(dir, sizeof dir, "%s/mods", home);
    mod_n = 0, mod_hash_n = 0;
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *e;
        char full[600];
        while ((e = readdir(d)) && mod_n < MODS_MOST) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || strlen(e->d_name) >= 64) continue;
            snprintf(full, sizeof full, "%s/%s", dir, e->d_name);
            if (!is_dir(full)) continue;
            memset(&mod_list[mod_n], 0, sizeof mod_list[0]);
            snprintf(mod_list[mod_n].name, sizeof mod_list[0].name, "%s", e->d_name);
            mod_n++;
        }
        closedir(d);
    }
    for (int a = 0; a < mod_n; a++)  // (by name, as they go in)
        for (int b = a + 1; b < mod_n; b++)
            if (strcasecmp(mod_list[a].name, mod_list[b].name) > 0) {
                ModInfo t = mod_list[a];
                mod_list[a] = mod_list[b], mod_list[b] = t;
            }
    static char on[64][64];
    const int n_on = mods_on_list(home, on, 64);
    for (int k = 0; k < mod_n; k++) {
        for (int j = 0; j < n_on; j++)
            if (!strcmp(on[j], mod_list[k].name)) mod_list[k].on = 1;
        char mdir[400], about[400];
        snprintf(mdir, sizeof mdir, "%s/%s", dir, mod_list[k].name);
        mod_cur = k;
        walk_files(mdir, "", 0, mod_count_file, NULL);
        snprintf(about, sizeof about, "%s/about.txt", mdir);
        FILE *f = fopen(about, "r");
        if (f) {
            if (fgets(mod_list[k].about, sizeof mod_list[0].about, f)) mod_list[k].about[strcspn(mod_list[k].about, "\r\n")] = 0;
            fclose(f);
        }
    }
    mods_clashes();
}
static int mods_write(const char *game) {
    char path[300];
    snprintf(path, sizeof path, ROOT "/%s/mods.cfg", game);
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    for (int k = 0; k < mod_n; k++)
        if (mod_list[k].on) fprintf(f, "%s\n", mod_list[k].name);
    return fclose(f) ? -1 : 0;
}
static int mods_on_count(void) {
    int n = 0;
    for (int k = 0; k < mod_n; k++) n += mod_list[k].on;
    return n;
}

// The list of a game's mods: A (or a tap on one) turns it on or off, at once saved; B (or the Back button) goes back.
static void mods_screen(Game *g) {
    mods_read(g->folder);
    int at = 0, top = 0;
    const char *saved = NULL;
    u64 saved_at = 0;
    const int rows_shown = 6, row_h = 58, list_y = 150;
    for (;;) {
        if (!appletMainLoop()) return;
        u64 b = pressed();
        int tx = 0, ty = 0;
        if (tapped(&tx, &ty)) {
            if (tx >= W - 48 - 180 && ty >= 40 && ty < 100) b |= HidNpadButton_B;  // (the Back button)
            for (int i = 0; i < rows_shown && top + i < mod_n; i++) {
                const int y = list_y + i * row_h;
                if (ty >= y && ty < y + row_h - 6 && tx >= 48 && tx < W - 48) at = top + i, b |= HidNpadButton_A;
            }
        }
        if (b & (HidNpadButton_B | HidNpadButton_Plus)) return;
        if (mod_n) {
            if (b & HidNpadButton_AnyUp) at = (at + mod_n - 1) % mod_n;
            if (b & HidNpadButton_AnyDown) at = (at + 1) % mod_n;
            if (b & HidNpadButton_A) {
                mod_list[at].on = !mod_list[at].on;
                mods_clashes();
                saved = mods_write(g->folder) ? "NOT saved: the card can't be written" : "Saved";
                saved_at = now_ms();
            }
        }
        if (at < top) top = at;
        if (at >= top + rows_shown) top = at - rows_shown + 1;
        char sub[200];
        snprintf(sub, sizeof sub, "%s  -  /nx2/%s/mods", g->name, g->folder);
        header('g', "Mods", sub, NULL);
        round_box(W - 48 - 180, 44, 180, 52, 12, C_CARD_HI);  // (Back, for a tap)
        text_mid(W - 48 - 90, 58, "Back", 2, C_TEXT);
        text(48, 112, mod_n ? "Turned on, they go in with the game when it starts. The same file in two: the one lower down is used."
                            : "No mods: put each in its own folder of /nx2/<game>/mods/ (romfs/ for files, exefs/ for code).",
             2, C_DIM, 0);
        for (int i = 0; i < rows_shown && top + i < mod_n; i++) {
            const ModInfo *m = &mod_list[top + i];
            const int y = list_y + i * row_h;
            round_box(48, y, W - 96, row_h - 6, 12, top + i == at ? C_CARD_HI : C_CARD);
            if (top + i == at) fill(48, y + 9, 6, row_h - 24, C_ACCENT);
            const int bx = 70, by = y + 11;  // (its box: ticked when on)
            round_box(bx, by, 30, 30, 6, m->on ? C_ACCENT : C_LINE);
            if (m->on) text(bx + 9, by + 6, "v", 2, C_BG, 0);
            else round_box(bx + 3, by + 3, 24, 24, 4, top + i == at ? C_CARD_HI : C_CARD);
            text(120, y + 8, m->name, 2, C_TEXT, 46);
            char what[200];
            snprintf(what, sizeof what, "%d file(s)%s", m->files, m->code ? ", with code (exefs)" : "");
            text(120, y + 30, what, 2, C_DIM, 46);
            if (m->on && m->shares)
                text(W - 72 - text_w("Same files as another mod on", 2), y + 19, "Same files as another mod on", 2, C_WARN, 0);
            else
                text(W - 72 - text_w(m->on ? "On" : "Off", 2), y + 19, m->on ? "On" : "Off", 2, m->on ? C_OK : C_DIM, 0);
        }
        if (mod_n > rows_shown) {  // (more than fit: where in the list this is)
            char more[60];
            snprintf(more, sizeof more, "%d-%d of %d", top + 1, top + rows_shown < mod_n ? top + rows_shown : mod_n, mod_n);
            text(W - 48 - text_w(more, 2), list_y + rows_shown * row_h, more, 2, C_DIM, 0);
        }
        const int hy = list_y + rows_shown * row_h + 30;
        const ModInfo *m = mod_n ? &mod_list[at] : NULL;
        const int clash = m && m->on && m->shares;
        round_box(48, hy, W - 96, H - 60 - hy - 12, 12, clash ? C_WARN_BG : C_BAR);
        static char help[700];
        if (!m)
            snprintf(help, sizeof help, "Each mod is a folder of /nx2/%s/mods/: romfs/ holds files laid over the game's own (the same "
                     "paths as in the game), exefs/ code files in place of the game's (main and the like). about.txt, if there, says "
                     "what it is.", g->folder);
        else if (clash)
            snprintf(help, sizeof help, "%s has %d file(s) the same as %s, also on. Both can be on: of each such file, the one of the "
                     "mod lower in this list is used.%s%s", m->name, m->shares, m->with, m->about[0] ? "  " : "", m->about);
        else if (m->about[0]) snprintf(help, sizeof help, "%s", m->about);
        else snprintf(help, sizeof help, "%s: %d file(s)%s. A turns it %s.", m->name, m->files, m->code ? ", code among them" : "",
                      m->on ? "off" : "on");
        text_wrap(72, hy + 16, help, 2, clash ? C_WARN : C_TEXT, 92, 28);
        char f[120];
        snprintf(f, sizeof f, "A  Turn on/off      B  Back      Up/Down  Move%s", touch_ok ? "      (or tap)" : "");
        footer(f);
        if (saved && now_ms() - saved_at < 2500) text(W - 48 - text_w(saved, 2), H - 40, saved, 2, saved[0] == 'S' ? C_OK : C_BAD, 0);
        present();
    }
}

// The screen. starting: a direct program's, before it starts the game (+, or A on Start, start it; B leaves); else Donor
// options' (B goes back). Returns 1 if the game is to be started. A tap on a row moves to it; a tap on the row there already
// does what A does.
enum { ROW_MODE, ROW_TITLE, ROW_SLOT, ROW_SELF, ROW_WHOLE, ROW_NGC, ROW_STANDIN, ROW_SDSAVES, ROW_MODS, ROW_ASK, ROW_START };
static int settings_screen(Game *g, int starting, const char *reason) {
    // (the rows shown, in order. The screen before a start leaves out whether the game may run in place of itself: Donor options
    // sets it, Yes by default; it has the Start button instead)
    int list[12], rows = 0;
    // (first of all, in both screens: whether the stand-in module goes in, and with it the saves on the card)
    list[rows++] = ROW_STANDIN, list[rows++] = ROW_SDSAVES;
    list[rows++] = ROW_MODE, list[rows++] = ROW_TITLE, list[rows++] = ROW_SLOT;
    if (!starting) list[rows++] = ROW_SELF;
    list[rows++] = ROW_WHOLE;
    if (!starting) list[rows++] = ROW_NGC;  // (advanced: Donor options only)
    list[rows++] = ROW_MODS;
    list[rows++] = ROW_ASK;
    mods_read(g->folder);
    if (starting) list[rows++] = ROW_START;
    int at = starting ? rows - 1 : 0;  // (an index in list)
    const char *saved = NULL;
    u64 saved_at = 0;
    int used[10] = {0};
    for (int k = 1; k <= 9; k++) used[k] = slot_used(g, k);
    static char missing[300];
    int blocked = reason != NULL;  // (why it didn't start, or Start pressed with a file missing: said in the box, in yellow)
    for (;;) {
        if (!appletMainLoop()) return 0;
        u64 b = pressed();
        // (as drawn below. More than nine rows, Donor options' with its advanced ones, are drawn lower: the help keeps its room)
        const int step = rows > 9 ? 40 : rows > 8 ? 44 : rows > 7 ? 50 : rows > 6 ? 54 : 60;
        const int row_h = step >= 50 ? 52 : step - 4;
        int tx = 0, ty = 0;
        if (tapped(&tx, &ty))
            for (int i = 0; i < rows; i++) {
                const int ry = 140 + i * step;
                if (ty < ry || ty >= ry + row_h || tx < 48 || tx >= W - 48) continue;
                if (i == at) b |= HidNpadButton_A;  // (the row there already: what A does)
                else at = i;
                if (list[i] == ROW_START) b |= HidNpadButton_A;  // (the button: at once)
            }
        if (b & (starting ? HidNpadButton_B : (HidNpadButton_B | HidNpadButton_Plus))) return 0;
        if (b & HidNpadButton_AnyUp) at = (at + rows - 1) % rows;
        if (b & HidNpadButton_AnyDown) at = (at + 1) % rows;
        if (starting && ((b & HidNpadButton_Plus) || (list[at] == ROW_START && (b & HidNpadButton_A)))) {
            if (!game_missing(g->folder, missing, sizeof missing)) return 1;
            blocked = 1, at = rows - 1, reason = NULL;
            say("not started: %s is missing\n", missing);
        }
        // (a title whose save is too small: the one the direct program warned of, or the chosen one)
        const u64 small = enlarge_target ? enlarge_target
                          : g->cfg.mode == MODE_TITLE && g->cfg.title && !save_fits(g->cfg.title, g->save, g->journal) ? g->cfg.title : 0;
        if (small && (b & HidNpadButton_Y)) {
            static char done[600];
            if (enlarge_now(small, g->save, g->journal, done, sizeof done) >= 0) {
                reason = done, blocked = 1, at = starting ? rows - 1 : at;
                if (save_fits(small, g->save, g->journal)) enlarge_target = 0;
            }
        }
        const int cur = list[at];  // (the row that has the focus)
        const int left = (b & HidNpadButton_AnyLeft) != 0;
        const int right = (b & HidNpadButton_AnyRight) != 0 || ((b & HidNpadButton_A) && cur != ROW_TITLE);
        DonorCfg was = g->cfg;
        const int itself = runs_as_itself(g);  // (then the save row is the one for that: the console's saves, or a slot)
        if (cur == ROW_MODE && (left || right)) {
            g->cfg.mode = (g->cfg.mode + (left ? 3 : 1)) % 4;
            if (g->cfg.mode == MODE_TITLE && !g->cfg.title) {
                pick_title(g);
                if (g->cfg.mode != MODE_TITLE) g->cfg.mode = was.mode;
            }
        } else if (cur == ROW_TITLE && (b & HidNpadButton_A)) {
            pick_title(g);
        } else if (cur == ROW_SLOT && (left || right) && itself) {
            g->cfg.selfsave = (g->cfg.selfsave + (left ? 9 : 1)) % 10;  // (0 the console's saves, then slots 1 to 9)
        } else if (cur == ROW_SLOT && (left || right)) {
            g->cfg.slot = (g->cfg.slot - 1 + (left ? 8 : 1)) % 9 + 1;
        } else if (cur == ROW_SELF && (left || right)) {
            g->cfg.self = !g->cfg.self;
        } else if (cur == ROW_NGC && (left || right)) {
            g->cfg.ngc = !g->cfg.ngc;
        } else if (cur == ROW_STANDIN && (left || right)) {
            // (the other of what it is now; said in donor.cfg only when it isn't the default for the game's kind)
            if (g->kind != 4) {
                const int to = !standin_of(&g->cfg, g->kind);
                g->cfg.standin = to == standin_default(g->kind) ? -1 : to;
            }
        } else if (cur == ROW_SDSAVES && (left || right) && !standin_of(&g->cfg, g->kind)) {
            // (locked while the stand-in is No: it is what serves them)
        } else if (cur == ROW_SDSAVES && (left || right)) {
            g->cfg.sdsaves = !g->cfg.sdsaves;
        } else if (cur == ROW_WHOLE && (left || right)) {
            g->cfg.whole = !g->cfg.whole;
        } else if (cur == ROW_ASK && (left || right)) {
            g->cfg.ask = !g->cfg.ask;
        } else if (cur == ROW_MODS && (b & (HidNpadButton_A | HidNpadButton_AnyRight))) {
            mods_screen(g);
            mods_read(g->folder);
        }
        if (memcmp(&was, &g->cfg, sizeof was)) {
            saved = cfg_write(g->folder, &g->cfg) ? "NOT saved: the card can't be written" : "Saved";
            saved_at = now_ms();
        }
        char sub[200];
        if (starting) {
            snprintf(sub, sizeof sub, "%s, through kaiHEN's LayeredFS", kind_name(g->kind));
            header('p', g->name, sub, NULL);
        } else {
            snprintf(sub, sizeof sub, "%s  -  %s", g->name, kind_name(g->kind));
            header('g', "Donor options", sub, NULL);
        }
        const int is_itself = runs_as_itself(g);  // (after this press's changes)
        if (is_itself)  // (the same game is installed, and it is the one taken: said, with what is recommended for its saves)
            text(48, 112, "The same game is installed: it runs in place of itself. Recommended: the console's saves.", 2, C_OK, 0);
        else text(48, 112, kind_rule(g->kind), 2, C_DIM, 0);
        const char *labels[11] = {"Runs in place of", "The chosen title", is_itself ? "Saves (in place of itself)" : "Save slot",
                                  "May run in place of itself", "Whole RomFS", "Name filter stand-in (advanced)",
                                  "Service stand-ins", "Saves on the card", "Mods", "Don't show this again", ""};
        char values[11][128];
        snprintf(values[ROW_MODE], sizeof values[0], "< %s >", mode_short[g->cfg.mode]);
        if (g->cfg.title)  // (said when it can't start now: its card out, or not downloaded; and its kind, 32 or 64-bit read)
            snprintf(values[ROW_TITLE], sizeof values[0], "%.40s (%s)%s", title_name(g->cfg.title), kind_of_title(g->cfg.title),
                     usable(g->cfg.title) ? "" : "  (not here now)");
        else snprintf(values[ROW_TITLE], sizeof values[0], "none yet (A: choose)");
        if (is_itself && !g->cfg.selfsave) snprintf(values[ROW_SLOT], sizeof values[0], "< The console's saves (recommended) >");
        else if (is_itself)
            snprintf(values[ROW_SLOT], sizeof values[0], "< Slot %d - %s >", g->cfg.selfsave, used[g->cfg.selfsave] ? "has a save" : "empty");
        else snprintf(values[ROW_SLOT], sizeof values[0], "< Slot %d - %s >", g->cfg.slot, used[g->cfg.slot] ? "has a save" : "empty");
        snprintf(values[ROW_SELF], sizeof values[0], "< %s >", g->cfg.self ? "Yes" : "No");
        snprintf(values[ROW_WHOLE], sizeof values[0], "< %s >", g->cfg.whole ? "Yes" : "No");
        snprintf(values[ROW_NGC], sizeof values[0], "< %s >", g->cfg.ngc ? "Yes" : "No");
        const int standin_now = standin_of(&g->cfg, g->kind);
        if (g->kind == 4) snprintf(values[ROW_STANDIN], sizeof values[0], "No (not for a 32-bit game)");
        else snprintf(values[ROW_STANDIN], sizeof values[0], "< %s >", standin_now ? "Yes" : "No");
        if (!standin_now) snprintf(values[ROW_SDSAVES], sizeof values[0], "No (needs Service stand-ins)");
        else snprintf(values[ROW_SDSAVES], sizeof values[0], "< %s >", g->cfg.sdsaves ? "Yes" : "No");
        int clashes = 0;
        for (int k = 0; k < mod_n; k++) clashes |= mod_list[k].on && mod_list[k].shares;
        if (mod_n) snprintf(values[ROW_MODS], sizeof values[0], "%d of %d on%s  (A: the list)", mods_on_count(), mod_n,
                            clashes ? ", some share files" : "");
        else snprintf(values[ROW_MODS], sizeof values[0], "None  (A: how to add them)");
        values[ROW_ASK][0] = values[ROW_START][0] = 0;
        int y = 140;
        for (int i = 0; i < rows; i++, y += step) {
            const int k = list[i];
            if (k == ROW_START) {  // (the button: the accent's colour, its frame brighter when it has the focus)
                if (i == at) round_box(44, y - 4, W - 88, 60, 14, C_TEXT);
                round_box(48, y, W - 96, 52, 12, C_ACCENT);
                char st[120];
                snprintf(st, sizeof st, "Start  %s", g->name);
                text_mid(W / 2, y + 12, st, 3, C_BG);
                continue;
            }
            const int dim = (k == ROW_TITLE && g->cfg.mode != MODE_TITLE) || (k == ROW_SDSAVES && !standin_now) ||
                            (k == ROW_STANDIN && g->kind == 4);
            round_box(48, y, W - 96, row_h, 12, i == at ? C_CARD_HI : C_CARD);
            if (i == at) fill(48, y + 9, 6, row_h - 18, C_ACCENT);
            const int ty0 = y + (row_h - 18) / 2;  // (a row's one line of text, in its middle)
            if (k == ROW_ASK) {
                if (row_h >= 52) {
                    text(72, y + 7, labels[k], 2, C_TEXT, 0);
                    text(72, y + 29, "If checked, it starts at once next time. Hold B while opening it to see this again.", 2, C_DIM, 0);
                } else {
                    text(72, ty0, labels[k], 2, C_TEXT, 0);  // (a lower row: its second line is in the help below)
                }
                const int bx = W - 72 - 30, by = y + (row_h - 30) / 2;
                round_box(bx, by, 30, 30, 6, g->cfg.ask ? C_LINE : C_ACCENT);
                if (g->cfg.ask) round_box(bx + 3, by + 3, 24, 24, 4, i == at ? C_CARD_HI : C_CARD);
                else text(bx + 9, by + 6, "v", 2, C_BG, 0);
                continue;
            }
            text(72, ty0, labels[k], 2, dim ? C_DIM : C_TEXT, 0);
            const int vx = W - 72 - text_w(values[k], 2);
            text(vx > 460 ? vx : 460, ty0, values[k], 2, dim ? C_DIM : C_ACCENT, 62);
        }
        // what the highlighted row means (or, once Start was pressed with a file missing, which one)
        round_box(48, y + 4, W - 96, H - 60 - (y + 4) - 12, 12, blocked ? C_WARN_BG : C_BAR);
        static char help[600];
        if (blocked && reason) snprintf(help, sizeof help, "%s", reason);
        else if (blocked)
            snprintf(help, sizeof help, "Can't start: %s isn't on the card. Install the game again (nx2layered.py install), or move its "
                     "files there, and open this again.", missing + 5);
        else if (cur == ROW_MODE) snprintf(help, sizeof help, "%s", mode_help[g->cfg.mode]);
        else if (cur == ROW_TITLE)
            snprintf(help, sizeof help, "Used when \"Runs in place of\" is \"One title\". A lists the titles of the kind this game "
                     "takes: installed, and the game cards the console knows (in or not).");
        else if (cur == ROW_SLOT && is_itself)
            snprintf(help, sizeof help, "The game runs in place of itself, so its saves on the console are its own: recommended, as a "
                     "plain start of it uses them. Left/Right: one of nine saves on the card instead (/nx2/%s/save-lfs is slot 1, "
                     "save-lfs-2 to save-lfs-9 the others): the console's own are copied aside and put back after (the next start, "
                     "or Put back and restore saves).", g->folder);
        else if (cur == ROW_SLOT)
            snprintf(help, sizeof help, "Which of nine saves on the card the game uses, for each user (/nx2/%s/save-lfs is slot 1, "
                     "save-lfs-2 to save-lfs-9 the others). Each keeps its own progress; an empty one starts the game anew. When the "
                     "game runs in place of itself, its own setting is used (the console's saves, unless a slot is chosen for it).",
                     g->folder);
        else if (cur == ROW_SELF)
            snprintf(help, sizeof help, "Yes (the default): the game may run in place of its own installed copy. Run so, it gets that "
                     "copy's installed update, add-on content and saves, which may not match the version on the card (colours or "
                     "files can come out wrong). No: only other titles.");
        else if (cur == ROW_NGC)
            snprintf(help, sizeof help, "Yes (the default): a game that opens the console's name filter (ngc, as a name is "
                     "entered) runs with a copy of its sdk whose filter needs no service and lets every name through. In place of a "
                     "title that doesn't allow that filter, the game would else close with an error. Only games whose code opens it "
                     "have the copy. No: the console's own filter.");
        else if (cur == ROW_SDSAVES)
            snprintf(help, sizeof help, "Yes (the default): the game reads and writes its saves straight in its slot on the card "
                     "(/nx2/%s/save-lfs...), and the title's own saves on the console are never touched or swapped. It is done by "
                     "the service stand-in module (so that is to be Yes too) and takes kaiHEN 20261201 or later; not for a 32-bit "
                     "game. No: the slot's saves are swapped with the title's while the game runs, as before. The saves are the "
                     "same either way: switch whenever a game has trouble saving.", g->folder);
        else if (cur == ROW_STANDIN)
            snprintf(help, sizeof help, "Helps many Switch games start and run in place of another title, and is what keeps their "
                     "saves on the card. It can keep a Switch 2 game (or a Switch 2 Edition) from starting, so it is No for those "
                     "by default, and Yes for Switch games. No also turns Saves on the card off. (Yes: a service the title doesn't "
                     "allow the game is answered with nothing instead of refused, which would close it. kaiHEN 20261201 or later.)");
        else if (cur == ROW_WHOLE)
            snprintf(help, sizeof help, "Yes (the default): the game's files are served as its whole RomFS, in place of the title's own, "
                     "which a game of many files needs to start with its own files. This takes kaiHEN 20261201 or later (romfs.replace) or "
                     "the nx2 fork; with an earlier kaiHEN this makes no difference either way. No: the game's files are laid over the title's one by one, as kaiHEN does.");
        else if (cur == ROW_MODS)
            snprintf(help, sizeof help, "The game's mods, each a folder of /nx2/%s/mods/ (romfs/ for files over the game's own, exefs/ "
                     "for code). A shows the list, to turn each on or off. Those on go in with the game when it starts, and back to "
                     "their folders when it is put back.", g->folder);
        else if (cur == ROW_ASK)
            snprintf(help, sizeof help, "Checked: opening this game's program starts the game at once, with these settings. To see "
                     "this screen again, hold B while opening it; Donor options can uncheck it too.");
        else if (is_itself && !g->cfg.selfsave)
            snprintf(help, sizeof help, "Starts the game in place of itself (its installed copy), with the console's saves: its code and "
                     "files are put in place of the installed ones, its saves are not touched, and it is started.");
        else if (is_itself)
            snprintf(help, sizeof help, "Starts the game in place of itself (its installed copy), with save slot %d: the console's saves "
                     "are copied aside, the slot's put in their place, and it is started.", g->cfg.selfsave);
        else if (predicted_donor(g))  // (the title it runs in place of, with its kind: 32 or 64-bit, as its main.npdm says)
            snprintf(help, sizeof help, "In place of %.60s (%s). Starts the game with these settings: its code and files are put in "
                     "place of that title, its saves (the slot above) in that title's, and the title is started.%s",
                     title_name(predicted_donor(g)), kind_of_title(predicted_donor(g)),
                     lfs_save_note == 1 ? " (How large a save it needs was taken from its saves on the card: its dump has no control data.)"
                     : lfs_save_note == 2 ? " How large a save it needs isn't known: a title with a small save may make it close when it saves."
                     : "");
        else
            snprintf(help, sizeof help, "Starts the game with these settings: its code and files are put in place of the chosen title, "
                     "its saves (the slot above) in that title's, and the title is started.%s",
                     lfs_save_note == 1 ? " (How large a save it needs was taken from its saves on the card: its dump has no control data.)"
                     : lfs_save_note == 2 ? " How large a save it needs isn't known: a title with a small save may make it close when it saves."
                     : "");
        text_wrap(72, y + 18, help, 2, blocked ? C_WARN : C_TEXT, 92, 28);
        if (starting)
            footer(small ? (cur == ROW_TITLE ? "+  Start      A  Choose a title      Y  Enlarge its save      B  Exit"
                                            : "+  Start      Y  Enlarge the title's save      Left/Right  Change      B  Exit")
                   : cur == ROW_TITLE ? "+  Start      A  Choose a title      B  Exit"
                                     : "+  Start      Left/Right  Change      B  Exit      Up/Down  Move");
        else footer(small ? (cur == ROW_TITLE ? "A  Choose a title      Y  Enlarge its save      B  Back"
                                             : "Y  Enlarge the chosen title's save      Left/Right  Change      B  Back")
                    : cur == ROW_TITLE ? "A  Choose a title      B  Back" : "Left/Right  Change      B  Back      Up/Down  Move");
        if (saved && now_ms() - saved_at < 2500) text(W - 48 - text_w(saved, 2), H - 40, saved, 2, saved[0] == 'S' ? C_OK : C_BAD, 0);
        present();
    }
}
