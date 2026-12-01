// Put everything back (an experiment's undo): for when a game started through kaiHEN's LayeredFS was left in another game's place
// and that game is to be played as itself, without starting another direct program first.
//
// Started from the homebrew menu, it looks at the card and shows what it found, then, on A:
//   1. the game in a donor's place (/nx2/.layered) is put back in its folder, the donor's own mods given back, and the
//      game's saves copied to the card while the donor gets its own back: what a direct program does when it starts (put_back,
//      lfs_core.h, the same code);
//   2. a game left in a donor's place with no state file (deleted, or a card from another console) is found by its own log
//      (/nx2/<game>/layered-log.txt says which folder it went to) and put back, when its folder lacks those files;
//   3. a donor's mods set aside (<folder>.kept) whose place is empty again are given back.
// Nothing in sdmc:/kaihen/contents/ that isn't known to be a game's is touched: a folder of mods stays as it is.
// On X, a donor's saves can also be put back as they were before any game ran in its place (the copy taken the first time,
// .donor-saves/<donor>/<user>/): the saves it has now are copied to .donor-saves/<donor>/before-restore/ first, and a user
// with no such copy keeps what it has. It asks first.
// What it did is in /nx2/restore-log.txt. HOME is held off while it works.
#include "lfs_core.h"

#include "lfs_screen.h"

#define LOG "sdmc:/nx2/restore-log.txt"

// ---------------------------------------------------------------- the screen (lfs_screen.h)
static void rheader(const char *step) {
    header('r', "Put back and restore saves", "nx2-layered - games started through kaiHEN's LayeredFS", step);
}

// ---------------------------------------------------------------- what is on the card
typedef struct {
    char what[160], detail[200];
    int st;      // (as mark's)
    int kind;    // 1 the state's game, 2 its saves, 3 a game found by its log, 4 a donor's mods set aside, 0 a note only
    char game[64];
    u64 folder;
    const char *root;  // (the folder the game's is in: ROOT, or OLD_ROOT for one left there by an earlier version)
} Item;
static Item items[24];
static int n_items;
static Item *add(int kind, int st, const char *what, const char *detail) {
    if (n_items >= 24) return NULL;
    Item *i = &items[n_items++];
    memset(i, 0, sizeof *i);
    i->kind = kind, i->st = st;
    snprintf(i->what, sizeof i->what, "%s", what);
    snprintf(i->detail, sizeof i->detail, "%s", detail ? detail : "");
    return i;
}
static int have_ns;
static void title_of(u64 id, char *out, size_t size) {
    char n[256] = {0};
    if (have_ns) name_of(id, n, sizeof n);
    if (n[0]) snprintf(out, size, "%s", n);
    else snprintf(out, size, "title %016llx", (unsigned long long)id);
}
static int hex16(const char *s, u64 *out) {
    if (strlen(s) != 16) return 0;
    for (int k = 0; k < 16; k++)
        if (!((s[k] >= '0' && s[k] <= '9') || (s[k] >= 'a' && s[k] <= 'f') || (s[k] >= 'A' && s[k] <= 'F'))) return 0;
    *out = strtoull(s, NULL, 16);
    return 1;
}
static int users_in(const char *dir) {  // (folders named as a user is: 32 hex digits)
    DIR *d = opendir(dir);
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)))
        if (strlen(e->d_name) == 32 && strspn(e->d_name, "0123456789abcdefABCDEF") == 32) n++;
    closedir(d);
    return n;
}

static char st_game[64];
static unsigned long long st_folder, st_donor;
static int st_kept, st_saves, st_slot, st_got;  // (st_got: the fields read from the state, 0 if there is none, -1 if it can't be read)
static u64 originals[16];               // (donors with a first copy of their saves on the card)
static const char *orig_root[16];       // (ROOT, or OLD_ROOT where an earlier version kept them)
static int n_originals;
static const char *st_root = ROOT;      // (where the state is: ROOT, or OLD_ROOT for one an earlier version left)

static void scan(void) {
    n_items = 0, n_originals = 0, st_got = 0;
    char t[200], d[200];
    st_root = exists(STATE) ? ROOT : OLD_ROOT;
    char st_path[64];
    snprintf(st_path, sizeof st_path, "%s/.layered", st_root);
    FILE *f = fopen(st_path, "r");
    if (f) {
        st_slot = 1;
        st_got = fscanf(f, "%63s %llx %d %llx %d %d", st_game, &st_folder, &st_kept, &st_donor, &st_saves, &st_slot);
        fclose(f);
        if (st_got != 3 && st_got != 5 && st_got != 6) st_got = -1;
        if (st_got == 3) st_donor = st_folder, st_saves = 0;
    }
    if (flow_busy())
        add(0, 4, "nx2-flow has a game in a title's place", "Open nx2-flow to put it back (it does when it starts); its saves aren't "
            "touched from here.");
    if (st_got < 0) add(0, 3, "The state file can't be read", "It is left as it is (.layered). Nothing of it can be put back from here.");
    else if (st_got) {
        char donor[128];
        title_of(st_donor, donor, sizeof donor);
        snprintf(t, sizeof t, "Put %s back in its folder", st_game);
        snprintf(d, sizeof d, "It is in the place of %s (sdmc:/kaihen/contents/%016llx)%s", donor, st_folder,
                 st_kept ? "; that game's own mods are given back too" : "");
        add(1, 0, t, d);
        if (st_saves) {
            char cur[160];
            snprintf(cur, sizeof cur, "%s/.donor-saves/%016llx/current", st_root, st_donor);
            snprintf(t, sizeof t, "Give %s its own saves back", donor);
            char sd[160];
            slot_dir_at(sd, sizeof sd, st_root, st_game, st_slot);
            snprintf(d, sizeof d, "%s's progress (save slot %d) is copied to %s first (%d user(s))", st_game, st_slot < 1 || st_slot > 9 ? 1 : st_slot,
                     sd + 5, users_in(cur));
            add(2, 0, t, d);
        }
    }
    // games left in a donor's place with no state: each game's log says where it went
    static const char *const roots[2] = {ROOT, OLD_ROOT};
    struct dirent *e;
    for (int r = 0; r < 2; r++) {
    DIR *top = opendir(roots[r]);
    while (top && (e = readdir(top))) {
        if (e->d_name[0] == '.' || (st_got > 0 && !strcmp(e->d_name, st_game))) continue;
        char home[300], log[320], line[512];
        snprintf(home, sizeof home, "%s/%s", roots[r], e->d_name);
        snprintf(log, sizeof log, "%s/layered-log.txt", home);
        FILE *l = fopen(log, "r");
        if (!l) continue;
        unsigned long long went = 0;
        int found = 0;
        while (fgets(line, sizeof line, l)) {
            const char *at = strstr(line, "are in " CONTENTS "/");
            if (at && sscanf(at + strlen("are in " CONTENTS "/"), "%16llx", &went) == 1) found = 1;
        }
        fclose(l);
        if (!found) continue;
        char a[300], b[300], at[160];
        snprintf(at, sizeof at, CONTENTS "/%016llx", went);
        snprintf(a, sizeof a, "%s/exefs", at), snprintf(b, sizeof b, "%s/exefs", home);
        const int code_there = is_dir(a) && !exists(b);
        snprintf(a, sizeof a, "%s/romfs.bin", at), snprintf(b, sizeof b, "%s/romfs.bin", home);
        const int files_there = exists(a) && !exists(b);
        if (!code_there && !files_there) continue;  // (it was put back: nothing of it is there)
        if (st_got > 0 && went == st_folder) continue;  // (that place is the state's game's)
        char donor[128];
        title_of(went, donor, sizeof donor);
        snprintf(t, sizeof t, "Put %s back in its folder", e->d_name);
        snprintf(d, sizeof d, "Found by its log, in the place of %s (%016llx), with no state file", donor, went);
        Item *i = add(3, 0, t, d);
        if (i) snprintf(i->game, sizeof i->game, "%.63s", e->d_name), i->folder = went, i->root = roots[r];
    }
    if (top) closedir(top);
    }
    // a donor's mods set aside, whose place is empty (the state's own are put back with its game)
    DIR *c = opendir(CONTENTS);
    while (c && (e = readdir(c))) {
        const size_t len = strlen(e->d_name);
        char id[17];
        u64 v;
        if (len != 21 || strcmp(e->d_name + 16, ".kept")) continue;
        memcpy(id, e->d_name, 16), id[16] = 0;
        if (!hex16(id, &v) || (st_got > 0 && st_kept && v == st_folder)) continue;
        char base[200];
        snprintf(base, sizeof base, CONTENTS "/%s", id);
        int busy = 0;
        for (int k = 0; k < n_items; k++) busy |= items[k].kind == 3 && items[k].folder == v;
        if (exists(base) && !busy) continue;  // (something is in its place that isn't ours: left alone)
        char donor[128];
        title_of(v, donor, sizeof donor);
        snprintf(t, sizeof t, "Give %s its own mods back", donor);
        snprintf(d, sizeof d, "sdmc:/kaihen/contents/%s.kept becomes %s again", id, id);
        Item *i = add(4, 0, t, d);
        if (i) i->folder = v;
    }
    if (c) closedir(c);
    // donors with their first copy of saves
    for (int r = 0; r < 2; r++) {
        char top_saves[64];
        snprintf(top_saves, sizeof top_saves, "%s/.donor-saves", roots[r]);
        DIR *s = opendir(top_saves);
        while (s && (e = readdir(s)) && n_originals < 16) {
            u64 v;
            char dir[200];
            snprintf(dir, sizeof dir, "%s/%s", top_saves, e->d_name);
            int dup = 0;
            if (hex16(e->d_name, &v)) for (int k = 0; k < n_originals; k++) dup |= originals[k] == v;
            if (hex16(e->d_name, &v) && !dup && users_in(dir) > 0) orig_root[n_originals] = roots[r], originals[n_originals++] = v;
        }
        if (s) closedir(s);
    }
}

// ---------------------------------------------------------------- the work, shown as it goes
static int working = -1;          // (the item being done)
static char last_line[256], last_file[300];
static int files_done;
static u64 last_draw;
static const char *work_title = "Putting everything back";
static void draw_work(void) {
    rheader("working");
    text(48, 120, work_title, 3, C_TEXT, 0);
    text(48, 156, "Don't take the card out or turn the console off. HOME is held off until this is done.", 2, C_WARN, 0);
    int y = 196;
    int done = 0;
    for (int k = 0; k < n_items; k++) {
        if (!items[k].kind) continue;
        round_box(48, y, W - 96, 64, 12, k == working ? C_CARD_HI : C_CARD);
        mark(66, y + 18, items[k].st);
        text(112, y + 12, items[k].what, 2, C_TEXT, 90);
        text(112, y + 38, items[k].detail, 2, C_DIM, 90);
        done += items[k].st >= 2;
        y += 74;
        if (y > H - 220) break;
    }
    int total = 0;
    for (int k = 0; k < n_items; k++) total += items[k].kind != 0;
    // the bar: steps done, and the step being done as a moving stripe
    const int bx = 48, by = H - 170, bw = W - 96, bh = 22;
    round_box(bx, by, bw, bh, 11, C_CARD);
    const int fillw = total ? bw * done / total : bw;
    if (fillw > 0) round_box(bx, by, fillw < 22 ? 22 : fillw, bh, 11, C_ACCENT);
    if (working >= 0 && done < total) {
        const int seg = total ? bw / total : bw;
        const int run = seg > 80 ? 80 : seg;
        const int off = (int)(now_ms() / 8 % (seg + run)) - run;
        const int x0 = bx + fillw + (off < 0 ? 0 : off), x1 = bx + fillw + (off + run > seg ? seg : off + run);
        if (x1 > x0) fill(x0, by + 4, x1 - x0, bh - 8, C_ACCENT_DIM);
    }
    char n[96];
    snprintf(n, sizeof n, "%d of %d steps  -  %d file(s) copied", done, total, files_done);
    text(48, by + 34, n, 2, C_DIM, 0);
    if (last_file[0]) text(48, by + 62, last_file, 2, C_DIM, 100);
    if (last_line[0]) text(48, by + 90, last_line, 2, C_TEXT, 100);
    footer("Working...");
    present();
}
static void tick(int force) {
    const u64 t = now_ms();
    if (!force && t - last_draw < 33) return;
    last_draw = t;
    appletMainLoop();  // (the system's messages answered; the work goes on to its end either way)
    draw_work();
}
static void on_line(const char *line) {
    snprintf(last_line, sizeof last_line, "%s", line);
    const size_t n = strlen(last_line);
    if (n && last_line[n - 1] == '\n') last_line[n - 1] = 0;
    tick(0);
}
static void on_file(const char *path) {
    files_done++;
    snprintf(last_file, sizeof last_file, "%s", path);
    tick(0);
}

// a game found by its log, with no state: its code and files moved back (never over what its folder has)
static int put_orphan(const Item *i) {
    char at[160], from[300], to[300];
    snprintf(at, sizeof at, CONTENTS "/%016llx", (unsigned long long)i->folder);
    int bad = 0;
    snprintf(from, sizeof from, "%s/exefs", at), snprintf(to, sizeof to, "%s/%s/exefs", i->root, i->game);
    snprintf(to, sizeof to, "%s/%s", i->root, i->game);
    if (mods_out(to, at) < 0) {  // (the mods' files, back in their mods first; lfs_core.h)
        say("  the mods' files couldn't all be moved back to their mods: nothing more is put back now\n");
        return -1;
    }
    stand_in_out(from, to);  // (the launcher's additions to the game's code, out first)
    snprintf(to, sizeof to, "%s/%s/exefs", i->root, i->game);
    if (is_dir(from) && !exists(to) && rename(from, to)) say("  %s not moved back to %s\n", from, to), bad = 1;
    snprintf(from, sizeof from, "%s/romfs.bin", at), snprintf(to, sizeof to, "%s/%s/romfs.bin", i->root, i->game);
    if (exists(from) && !exists(to) && rename(from, to)) say("  %s not moved back to %s\n", from, to), bad = 1;
    snprintf(from, sizeof from, "%s/romfs.whole", at), snprintf(to, sizeof to, "%s/%s/romfs.whole", i->root, i->game);  // (its mark)
    if (exists(from) && (exists(to) ? remove(from) : rename(from, to))) say("  %s not moved back to %s\n", from, to), bad = 1;  // (an empty mark)
    snprintf(from, sizeof from, "%s/romfs.replace", at);  // (kaiHEN 20261201's name for it, made anew at each start)
    if (exists(from) && remove(from)) say("  %s not removed\n", from), bad = 1;
    snprintf(from, sizeof from, "%s/nx2.ini", at);  // (the nx2 fork's paths file, the same)
    if (exists(from) && remove(from)) say("  %s not removed\n", from), bad = 1;
    snprintf(from, sizeof from, "%s/romfs.layer.bin", at), snprintf(to, sizeof to, "%s/%s/romfs.layer.bin", i->root, i->game);
    if (exists(from) && !exists(to) && rename(from, to)) say("  %s not moved back to %s\n", from, to), bad = 1;
    snprintf(from, sizeof from, "%s/romfs", at), snprintf(to, sizeof to, "%s/%s/romfs", i->root, i->game);  // (its loose files)
    if (is_dir(from) && !exists(to) && rename(from, to)) say("  %s not moved back to %s\n", from, to), bad = 1;
    rmdir(at);  // (only if it is empty now)
    snprintf(from, sizeof from, "%s.kept", at);
    if (!bad && exists(from) && !exists(at) && rename(from, at)) say("  %s not put back as %s\n", from, at), bad = 1;
    say("%s's code and files %s from %s\n", i->game, bad ? "NOT all moved back" : "moved back", at);
    return bad ? -1 : 0;
}
static int put_kept(const Item *i) {
    char at[160], from[180];
    snprintf(at, sizeof at, CONTENTS "/%016llx", (unsigned long long)i->folder);
    snprintf(from, sizeof from, "%s.kept", at);
    if (!exists(from)) return 0;  // (a game put back before this step gave them back already)
    rmdir(at);
    if (exists(at) || rename(from, at)) {
        say("%s not put back as %s\n", from, at);
        return -1;
    }
    say("%s put back as %s\n", from, at);
    return 0;
}

static void put_everything_back(void) {
    work_title = "Putting everything back";
    files_done = 0, last_file[0] = last_line[0] = 0;
    for (int k = 0; k < n_items; k++) {
        Item *i = &items[k];
        if (!i->kind || i->st >= 2) continue;
        working = k, i->st = 1;
        tick(1);
        int rc = 0;
        if (i->kind == 1) {
            rc = put_back();  // (the game, its donor's mods, and its saves: one step of the direct programs, as they do it)
            for (int j = 0; j < n_items; j++)
                if (items[j].kind == 2) items[j].st = rc < 0 && state_left() ? 3 : 2;
        } else if (i->kind == 3) rc = put_orphan(i);
        else if (i->kind == 4) rc = put_kept(i);
        if (i->kind != 2) i->st = rc < 0 ? 3 : 2;
        tick(1);
    }
    working = -1;
}

// a donor's saves as they were before any game ran in its place
static int restore_original(u64 donor, const char *root) {
    static FsSaveDataInfo users[16];
    const int n = donor_saves(donor, users, 16);
    if (n < 0) {
        say("the system's list of saves can't be read: nothing done\n");
        return -1;
    }
    char base[160], safe[180];
    snprintf(base, sizeof base, "%s/.donor-saves/%016llx", root, (unsigned long long)folder_of(donor));
    snprintf(safe, sizeof safe, "%s/before-restore", base);
    mkdir(safe, 0777);
    int bad = 0, done = 0;
    for (int k = 0; k < n; k++) {
        char orig[256], keep[256];
        user_dir(orig, sizeof orig, base, &users[k]);
        user_dir(keep, sizeof keep, safe, &users[k]);
        if (!is_dir(orig)) {
            say("a user has no first copy (it had no save then): its save is left as it is\n");
            continue;
        }
        // what the user has now, kept first; a copy that isn't whole stops this user before anything is written
        FsFileSystem fs;
        rm_tree(keep);
        copy_errors = 0;
        if (R_FAILED(open_save(&users[k], 0, &fs))) copy_errors++;
        else copy_dir(&fs, "/", keep, 0), fsFsClose(&fs);
        if (copy_errors) {
            say("a user's save couldn't be copied whole to %s: left as it is\n", keep);
            bad = 1;
            continue;
        }
        if (R_FAILED(open_save(&users[k], 1, &fs))) {
            say("a user's save can't be opened to write: left as it is\n");
            bad = 1;
            continue;
        }
        copy_errors = 0;
        if (R_FAILED(fsFsCleanDirectoryRecursively(&fs, "/"))) copy_errors++;
        copy_in(&fs, orig, "/", 0);
        if (R_FAILED(fsFsCommit(&fs))) copy_errors++;
        if (copy_errors) {  // (the one it had put back, from the copy just made)
            say("a user's first save went back with %d errors: the one it had is put back (%s)\n", copy_errors, keep);
            copy_errors = 0;
            fsFsCleanDirectoryRecursively(&fs, "/");
            copy_in(&fs, keep, "/", 0);
            fsFsCommit(&fs);
            bad = 1;
        } else
            done++;
        fsFsClose(&fs);
    }
    say("%016llx: %d of %d user(s) given their first save back; what they had is in %s\n", (unsigned long long)donor, done, n, safe);
    return bad ? -1 : 0;
}

// ---------------------------------------------------------------- the screens
static PadState pad;
static u64 pressed(void) {
    padUpdate(&pad);
    return padGetButtonsDown(&pad);
}
static void draw_found(void) {
    rheader("1 / 2");
    int todo = 0;
    for (int k = 0; k < n_items; k++) todo += items[k].kind != 0;
    text(48, 120, todo ? "This is what will be put back:" : "Nothing is in another game's place.", 3, C_TEXT, 0);
    if (!todo) text(48, 160, "Every game's code and files are in their own folders, and every game has its own saves.", 2, C_DIM, 0);
    int y = todo ? 170 : 200;
    for (int k = 0; k < n_items && y < H - 200; k++, y += 74) {
        round_box(48, y, W - 96, 64, 12, C_CARD);
        mark(66, y + 18, items[k].kind ? 0 : items[k].st);
        text(112, y + 12, items[k].what, 2, C_TEXT, 90);
        text(112, y + 38, items[k].detail, 2, C_DIM, 90);
    }
    if (n_originals) {
        round_box(48, H - 150, W - 96, 74, 12, C_CARD);
        char s[128];
        snprintf(s, sizeof s, "%d game(s) have a copy of their saves from before any game ran in their place.", n_originals);
        text(72, H - 136, s, 2, C_TEXT, 0);
        text(72, H - 106, "X puts one game's saves back as they were then (what it has now is kept on the card).", 2, C_DIM, 0);
    }
    char hints[128];
    snprintf(hints, sizeof hints, "%s%s+  Exit", todo ? "A  Put everything back      " : "",
             n_originals ? "X  First saves...      " : "");
    footer(hints);
    present();
}
static void draw_done(int ok) {
    rheader("2 / 2");
    text(48, 120, ok ? "Everything is back where it belongs." : "Not everything could be put back.", 3, ok ? C_OK : C_BAD, 0);
    text(48, 160, ok ? "The games can be started as themselves now, from HOME." : "Nothing was lost: start this again, or read the log.", 2,
         C_DIM, 0);
    int y = 200;
    for (int k = 0; k < n_items && y < H - 160; k++, y += 74) {
        round_box(48, y, W - 96, 64, 12, C_CARD);
        mark(66, y + 18, items[k].st);
        text(112, y + 12, items[k].what, 2, C_TEXT, 90);
        text(112, y + 38, items[k].detail, 2, C_DIM, 90);
    }
    text(48, H - 110, "What was done: /nx2/restore-log.txt", 2, C_DIM, 0);
    footer("+  Exit      B  Back");
    present();
}
// which donor's first saves: returns its index, or -1
static int pick_original(void) {
    int at = 0;
    char names[16][128];
    for (int k = 0; k < n_originals; k++) title_of(originals[k], names[k], sizeof names[k]);
    for (;;) {
        if (!appletMainLoop()) return -1;
        const u64 b = pressed();
        if (b & HidNpadButton_B) return -1;
        if (b & HidNpadButton_AnyUp) at = (at + n_originals - 1) % n_originals;
        if (b & HidNpadButton_AnyDown) at = (at + 1) % n_originals;
        if (b & HidNpadButton_A) return at;
        rheader("first saves");
        text(48, 120, "Which game's saves go back as they were before any game ran in its place?", 2, C_TEXT, 0);
        int y = 160;
        for (int k = 0; k < n_originals && y < H - 150; k++, y += 66) {
            round_box(48, y, W - 96, 56, 12, k == at ? C_CARD_HI : C_CARD);
            if (k == at) fill(48, y + 10, 6, 36, C_ACCENT);
            char dir[160], s[200];
            snprintf(dir, sizeof dir, "%s/.donor-saves/%016llx", orig_root[k], (unsigned long long)originals[k]);
            snprintf(s, sizeof s, "%016llx  -  %d user(s)", (unsigned long long)originals[k], users_in(dir));
            text(72, y + 10, names[k], 2, C_TEXT, 60);
            text(72, y + 32, s, 2, C_DIM, 0);
        }
        footer("A  Choose      B  Back      Up/Down  Move");
        present();
    }
}
static int confirm(const char *title) {
    for (;;) {
        if (!appletMainLoop()) return 0;
        const u64 b = pressed();
        if (b & HidNpadButton_B) return 0;
        if (b & HidNpadButton_A) return 1;
        rheader("are you sure?");
        round_box(140, 170, W - 280, 330, 18, C_WARN_BG);
        text_mid(W / 2, 200, title, 3, C_WARN);
        text_mid(W / 2, 260, "Each user's save goes back to what it was before any game ran in its place.", 2, C_TEXT);
        text_mid(W / 2, 292, "The progress made since then is NOT kept in the game: it is copied first to", 2, C_TEXT);
        text_mid(W / 2, 324, "/nx2/.donor-saves/<game>/before-restore/, to be put back by hand if wanted.", 2, C_TEXT);
        text_mid(W / 2, 372, "A user that had no save then keeps the one it has.", 2, C_DIM);
        text_mid(W / 2, 440, "A  Yes, put them back          B  No", 2, C_TEXT);
        footer("A  Yes      B  No");
        present();
    }
}

int main(int argc, char **argv) {
    (void)argc, (void)argv;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    padUpdate(&pad);  // (the A that started this, still held, isn't taken as an A pressed here)
    screen_open();
    mkdir("sdmc:/nx2", 0777);
    log_file = fopen(LOG, "w");
    say("put back and restore saves\n");
    rheader(NULL);
    text_mid(W / 2, 340, "Looking at the card...", 3, C_TEXT);
    present();
    have_ns = R_SUCCEEDED(nsInitialize());
    scan();
    say("found: %d thing(s) to put back; %d game(s) with a first copy of their saves\n", n_items, n_originals);
    lfs_said = on_line, lfs_copied = on_file;
    int leave = 0;
    while (!leave && appletMainLoop()) {
        draw_found();
        const u64 b = pressed();
        int todo = 0;
        for (int k = 0; k < n_items; k++) todo += items[k].kind != 0 && items[k].st < 2;
        if (b & HidNpadButton_Plus) break;
        int did = 0, ok = 1;
        if ((b & HidNpadButton_A) && todo) {
            appletBeginBlockingHomeButton(0);
            put_everything_back();
            appletEndBlockingHomeButton();
            for (int k = 0; k < n_items; k++) ok &= items[k].st != 3;
            did = 1;
        } else if ((b & HidNpadButton_X) && n_originals && flow_busy()) {
            say("first saves: not while nx2-flow has a game in place\n");  // (the title's saves may be that game's now)
        } else if ((b & HidNpadButton_X) && n_originals) {
            const int k = pick_original();
            if (k < 0) continue;
            char name[128], t[200];
            title_of(originals[k], name, sizeof name);
            snprintf(t, sizeof t, "Put back %.60s's first saves?", name);
            if (!confirm(t)) continue;
            appletBeginBlockingHomeButton(0);
            // (a game still in that donor's place, with its saves swapped, is put back first: the saves are the donor's again)
            if (st_got > 0) put_everything_back();
            if (st_got > 0 && state_left()) {
                say("the game in a donor's place couldn't be put back: the first saves are not touched\n");
                ok = 0;
            } else {
                const int at = n_items;
                Item *i = add(5, 0, t, "What each user has now is copied to the card first");
                work_title = "Putting first saves back";
                files_done = 0, last_file[0] = last_line[0] = 0;
                if (i) working = at, i->st = 1;
                tick(1);
                const int rc = restore_original(originals[k], orig_root[k]);
                if (i) i->st = rc < 0 ? 3 : 2;
                working = -1;
                ok = rc >= 0;
            }
            appletEndBlockingHomeButton();
            did = 1;
        }
        if (!did) continue;
        say(ok ? "done\n" : "done, NOT all of it\n");
        for (;;) {
            if (!appletMainLoop()) {
                leave = 1;
                break;
            }
            draw_done(ok);
            const u64 c = pressed();
            if (c & HidNpadButton_Plus) {
                leave = 1;
                break;
            }
            if (c & HidNpadButton_B) break;
        }
        // (back to the first screen: the card looked at again)
        lfs_said = NULL, lfs_copied = NULL;
        scan();
        lfs_said = on_line, lfs_copied = on_file;
    }
    if (have_ns) nsExit();
    if (log_file) fclose(log_file);
    screen_close();
    return 0;
}
