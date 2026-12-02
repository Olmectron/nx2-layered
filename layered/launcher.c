// A game you own, started by the console itself in place of a title installed on it, through kaiHEN's LayeredFS (an experiment).
//
// tools/layered.py builds one of these for each game: LFS_NAME (its folder, /nx2/<name>/), LFS_TITLE (its title id) and
// LFS_KIND (lfs_donor.h: 1 a compatibility-mode game, 2 a native game, 3 an enhanced edition) are given at the build. The game's
// code (exefs/: its modules, and stubs for the ones it hasn't) and its files (romfs.bin) are on the card in its folder. Started
// from the homebrew menu, this:
//   1. puts back what an earlier start moved (one game's at a time is in place: the state is /nx2/.layered);
//   2. shows the game's settings (lfs_settings.h; not when "don't show this again" is checked, unless B is held as it opens),
//      then picks the title the game is to run in place of, the "donor", as Donor options chose for it (/nx2/<name>/donor.cfg,
//      lfs_donor.h): by default the title the homebrew menu was started over when it is of the right kind (the game itself too),
//      else another of that kind that can start now, the game itself last; or always that title, one at random, or one chosen;
//   3. moves the game's exefs/ and romfs.bin into sdmc:/kaihen/contents/<donor's folder>/ (renames on the card: nothing copied),
//      setting aside a folder of mods the donor had there;
//   4. copies the donor's saves to the card, read-only, the first time it is used, and puts the game's own saves in its place
//      (swap_in; the next start, or Put back and restore saves, swaps them back);
//   5. asks the system to start the donor, and ends: kaiHEN serves the game's code and files in the donor's place. A donor on a
//      game card that isn't in is set up all the same, and a full screen asks for its card: close this title and open that one.
// Putting everything back without starting a game is Put back and restore saves' (layered/restore.c).
// What it did is in /nx2/<name>/layered-log.txt.
#include <switch.h>

#ifndef LFS_NAME
#error LFS_NAME, LFS_TITLE and LFS_KIND are given by tools/layered.py
#endif
#ifndef LFS_DISPLAY
#define LFS_DISPLAY LFS_NAME  // (the game's name as the homebrew menu shows it, for the on-screen message; the short name if none)
#endif

#ifndef LFS_SERVICES
#define LFS_SERVICES ""  // (the services its main.npdm uses, "name " each: given at the build; a donor that lacks one is warned of)
#endif
#ifndef LFS_SRS
#define LFS_SRS 0u  // (the system resource size its main.npdm asks for: given at the build; a donor that keeps less isn't taken)
#endif
#ifndef LFS_GPU
#define LFS_GPU 0u  // (a native Switch 2 game's graphics memory, main.npdm's word at 0x10: given at the build)
#endif
#ifndef LFS_STACK
#define LFS_STACK 0u  // (its main thread's stack size, main.npdm's word at 0x1C: given at the build)
#endif
#ifndef LFS_FLAGS
#define LFS_FLAGS -1  // (its main.npdm's flags byte, 0x0C: given at the build; a 32-bit game's is put in a 64-bit title's npdm)
#endif
#ifndef LFS_ASPACE
#define LFS_ASPACE -1  // (a 32-bit game's address space, from its main.npdm: given at the build for kind 4)
#endif
#ifndef LFS_VERSION
#define LFS_VERSION ""  // (the game's version as built in, with its update if one was given: its display version)
#endif
#ifndef LFS_SAVE
#define LFS_SAVE 0ull     // (the size of a user's save the game asks for, and of its journal: given at the build, from its control
#define LFS_JOURNAL 0ull  // data; 0 when not known, and then nothing is checked)
#endif
#define HOME "sdmc:/nx2/" LFS_NAME
#include "lfs_core.h"  // (the state and how it is undone, the copies of saves, a title's name)

static u64 state_folder;  // (what move_in wrote to the state file, for the saves' fields added after it)
static int state_kept;

#include "lfs_donor.h"   // (the kinds, their rule, and Donor options' choice)
#include "lfs_screen.h"  // (the full-screen messages)
#include "lfs_settings.h"  // (the settings shown before the game starts)

static int is_self(u64 d) { return folder_of(d) == folder_of(LFS_TITLE); }
static DonorCfg cfg;
static u64 host;        // (the title the homebrew menu was started over: its 01 record for an enhanced edition)
static char why[300];   // (why there is no donor, for the message)
// may d be the donor: one title per game, of the game's kind, and not the game itself unless the options allow it (they do by
// default: run in its own place it gets the installed copy's update and saves, which may not match the version on the card)
static u64 need_save = LFS_SAVE, need_journal = LFS_JOURNAL;  // (the game's save: from the build, else its installed copy's)
static int save_first;  // (set while the automatic and random choices look for a title whose save is large enough)
static int allowed(u64 d, int prefer) {
    return listed(d) && of_kind(LFS_KIND, d, prefer) && (cfg.self || !is_self(d)) &&
           (!save_first || is_self(d) || save_fits(d, need_save, need_journal));
}
// a known title of the kind whose game card isn't in (it is set up, and its card asked for)
static u64 a_card(void) {
    for (int pass = 0; pass < (LFS_KIND == 3 ? 2 : 1); pass++)
        for (int k = 0; k < lfs_n; k++)
            if (allowed(lfs_ids[k], pass == 0) && on_card(lfs_ids[k]) && !usable(lfs_ids[k])) return lfs_ids[k];
    for (int pass = 0; pass < (LFS_KIND == 3 ? 2 : 1); pass++)  // (then one that can't start for another reason: not downloaded)
        for (int k = 0; k < lfs_n; k++)
            if (allowed(lfs_ids[k], pass == 0) && !usable(lfs_ids[k])) return lfs_ids[k];
    return 0;
}
static void none_of_kind(void) {
    snprintf(why, sizeof why, "This console has no title to run it in place of: it runs in place of %s%s. Insert any such game "
             "card and start it once from HOME (the console then knows it), or install such a game, and open this again.",
             LFS_KIND == 1 ? "a 64-bit compatibility-mode title" : LFS_KIND == 2 ? "a native title"
             : LFS_KIND == 4 ? "a 32-bit compatibility-mode title (with the same address space)" : "an enhanced edition (a Switch game with its edition for the newer console installed), or any 64-bit compatibility-mode title (a Switch game)",
             cfg.self ? "" : " other than the game itself (Donor options)");
}
// The donor, by the options; 0 if there is none (`why` says why).
static u64 pick(void) {
    const int passes = LFS_KIND == 3 || LFS_KIND == 4 ? 2 : 1;
    lfs_by_hand = cfg.mode == MODE_CURRENT || cfg.mode == MODE_TITLE;  // (kind 4: a title of unknown kind only when chosen so)
    if (cfg.mode == MODE_CURRENT || cfg.mode == MODE_TITLE) {
        const u64 d = cfg.mode == MODE_CURRENT ? host : cfg.title;
        const char *what = cfg.mode == MODE_CURRENT ? "The title the homebrew menu was opened over" : "The title chosen in Donor options";
        if (!d || !has(d)) {
            snprintf(why, sizeof why, "%s isn't one this console lists. Choose another in Donor options.", what);
            return 0;
        }
        if (!allowed(d, 0)) {
            if (never_donor(d)) snprintf(why, sizeof why, "%s is never used as a title to run a game in place of. Choose another.", what);
            else if (is_self(d)) snprintf(why, sizeof why, "%s is the game itself, which Donor options say it may not replace.", what);
            else if (!srs_fits(d))
                snprintf(why, sizeof why, "%s keeps %lld KB of system memory for a game's process, and %s needs %u KB: in its place it "
                         "would close as it starts. Choose a title that keeps as much (the list of titles shows only those).", what,
                         title_srs(d) >> 10, LFS_DISPLAY, (unsigned)(LFS_SRS >> 10));
            else snprintf(why, sizeof why, "%s is a title of this kind: %s; and %s %s Open it over another title, or change Donor options.", what,
                          kind_of_title(d), LFS_DISPLAY, kind_rule(LFS_KIND));
            return 0;
        }
        return d;
    }
    // (automatic and at random: first among the titles whose save is as large as the game's asks for, then among all)
    for (save_first = 1; save_first >= 0; save_first--) {
        if (cfg.mode == MODE_RANDOM) {
            static u64 cands[512];
            int n = 0;
            for (int pass = 0; pass < passes && !n; pass++)
                for (int k = 0; k < lfs_n; k++)
                    if (allowed(lfs_ids[k], pass == 0) && usable(lfs_ids[k])) cands[n++] = lfs_ids[k];
            if (n) {
                const u64 d = cands[randomGet64() % (u64)n];
                say("at random, of %d that can start now%s\n", n, save_first ? " with a save large enough" : "");
                save_first = 0;
                return d;
            }
        } else {  // (auto: the host, then another that can start now, the game itself last)
            for (int pass = 0; pass < passes; pass++) {
                const int prefer = pass == 0;
                u64 d = 0;
                if (host && has(host) && allowed(host, prefer) && usable(host)) d = host;
                for (int k = 0; k < lfs_n && !d; k++)
                    if (!is_self(lfs_ids[k]) && allowed(lfs_ids[k], prefer) && usable(lfs_ids[k])) d = lfs_ids[k];
                if (!d && has(LFS_TITLE) && allowed(LFS_TITLE, prefer) && usable(LFS_TITLE)) d = LFS_TITLE;
                if (d) {
                    save_first = 0;
                    return d;
                }
            }
        }
    }
    save_first = 0;
    const u64 card = a_card();
    if (!card) none_of_kind();
    return card;
}

// A full screen, drawn by this program (not the system's dialog, which closed the title under the homebrew menu with an error,
// 2026-11-28), until + or B: then this returns to the homebrew menu, and the title is closed from HOME by the user.
// The second question, in red, before a 32-bit game starts in place of a title whose kind can't be read (after the yellow note in
// the settings was passed with +): X yes, B no. Tried on the console with a 64-bit title: the console closes the game with an
// error (2026-11-28), and the saves stay swapped until Put back and restore saves.
static int bits_asked(const char *dname) {
    if (!px && !screen_open()) return 0;
    for (;;) {
        if (!appletMainLoop()) return 0;
        const u64 b = pressed();
        if (b & (HidNpadButton_B | HidNpadButton_Plus)) return 0;
        if (b & HidNpadButton_X) return 1;
        header('!', "Start it anyway?", LFS_DISPLAY, NULL);
        round_box(92, 124, W - 184, 496, 18, C_BAD);
        round_box(96, 128, W - 192, 488, 16, rgb(60, 16, 18));
        text_mid(W / 2, 150, "IMPORTANT: THIS WILL MOST LIKELY FAIL", 3, C_BAD);
        char t[600];
        snprintf(t, sizeof t, LFS_DISPLAY " is a 32-bit game. Whether %s is a 32-bit game too can't be read on this console, and "
                 "most games are 64-bit: in place of a 64-bit one, the console closes it with an error as it starts.", dname);
        int y = text_wrap(132, 200, t, 2, C_TEXT, 84, 30) + 14;
        y = text_wrap(132, y, "Nothing is damaged by that, but the title's saves stay swapped and its place stays taken until you open "
                      "Put back and restore saves. If the screen stays black, open the title the homebrew menu runs over plainly "
                      "first (A only), close it, then open it again holding R.", 2, rgb(255, 190, 190), 84, 30) + 14;
        text_wrap(132, y, "Start it all the same?", 2, C_TEXT, 84, 30);
        footer("X  Yes, start it all the same      B  No, choose another title");
        present();
    }
}

// ---- What it is doing, on screen while it works (before the settings, and after them until the title is started), in the
// style of the settings: the steps, the one at work turning, its last log line and how many files so far. Without it the screen
// stayed black for some seconds (the mods' files, the saves, the titles read). Drawn from the log's lines and the files moved
// or copied (lfs_said, lfs_copied: lfs_core.h), at most 30 times a second. ----
static const char *const prog_steps[] = {"Putting back what the last start moved", "Reading the console's titles and saves",
                                         "Putting the game in place, with its mods", "Its saves into the title's"};
#define PROG_N 4
static int prog_on, prog_st[PROG_N], prog_files;
static char prog_line[200];
static u64 prog_last;
static void prog_draw(int force) {
    if (!prog_on) return;
    const u64 t = now_ms();
    if (!force && t - prog_last < 33) return;
    prog_last = t;
    appletMainLoop();  // (the system's messages answered; the work goes on either way)
    if (!screen_open()) return;
    header('p', LFS_DISPLAY, "Getting it ready: a few seconds", NULL);
    int y = 140;
    for (int k = 0; k < PROG_N; k++, y += 64) {
        round_box(48, y, W - 96, 52, 12, prog_st[k] == 1 ? C_CARD_HI : C_CARD);
        if (prog_st[k] == 1) fill(48, y + 9, 6, 34, C_ACCENT);
        mark(70, y + 12, prog_st[k]);
        text(118, y + 17, prog_steps[k], 2, prog_st[k] ? C_TEXT : C_DIM, 0);
    }
    round_box(48, y + 4, W - 96, H - 60 - (y + 4) - 12, 12, C_BAR);
    if (prog_files) {
        char n[80];
        snprintf(n, sizeof n, "%d file(s) so far", prog_files);
        text(72, y + 22, n, 2, C_ACCENT, 0);
    }
    text_wrap(72, y + (prog_files ? 56 : 22), prog_line, 2, C_DIM, 92, 28);
    footer("Working: the game starts by itself when this is done");
    present();
}
static void prog_said(const char *line) {
    snprintf(prog_line, sizeof prog_line, "%s", line);
    prog_line[strcspn(prog_line, "\n")] = 0;
    prog_draw(0);
}
static void prog_file(const char *path) {
    (void)path;
    prog_files++;
    prog_draw(0);
}
static void prog_step(int k) {  // (step k at work, the ones before it done)
    prog_on = 1;
    for (int j = 0; j < k; j++)
        if (prog_st[j] != 3) prog_st[j] = 2;
    prog_st[k] = 1, prog_files = 0;
    prog_draw(1);
}

static void message(char mark_, const char *title, const char *body, const char *body2) {
    prog_on = 0;  // (the progress is over: this screen is the message's)
    say("on screen: %s\n", title);
    if (!px && !screen_open()) return;
    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    padUpdate(&pad);
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & (HidNpadButton_Plus | HidNpadButton_B)) break;
        header(mark_, LFS_DISPLAY, "nx2-layered - started through kaiHEN's LayeredFS", NULL);
        round_box(96, 140, W - 192, 490, 18, mark_ == '!' ? C_WARN_BG : C_CARD);
        text_mid(W / 2, 170, title, 3, mark_ == '!' ? C_WARN : C_TEXT);
        int y = 226;
        for (const char *line = body; *line;) {  // (one paragraph per line of the body: the steps one under another)
            const char *end = strchr(line, '\n');
            char part[400];
            snprintf(part, sizeof part, "%.*s", (int)(end ? end - line : (long)strlen(line)), line);
            y = text_wrap(140, y, part, 2, C_TEXT, 82, 32) + 10;
            line = end ? end + 1 : line + strlen(line);
        }
        if (body2) text_wrap(140, y + 20, body2, 2, C_DIM, 82, 32);
        footer("+  Back to the homebrew menu");
        present();
    }
    screen_close();
}
#define LOGNOTE "What was done is in /nx2/" LFS_NAME "/layered-log.txt."


// The size of the game's saves on the card, the largest user's of any slot: all its files, and the largest file. 0 if there are none.
static void files_of(const char *dir, u64 *total, u64 *largest, int depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[512];
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 8) files_of(p, total, largest, depth + 1);
        } else {
            *total += (u64)st.st_size;
            if ((u64)st.st_size > *largest) *largest = (u64)st.st_size;
        }
    }
    closedir(d);
}
static int card_save_sizes(u64 *total, u64 *largest) {
    *total = *largest = 0;
    for (int k = 1; k <= 9; k++) {
        char slot[200];
        slot_dir(slot, sizeof slot, LFS_NAME, k);
        DIR *d = opendir(slot);
        if (!d) continue;
        struct dirent *e;
        while ((e = readdir(d))) {
            if (strlen(e->d_name) != 32) continue;  // (a user's folder)
            char user[300];
            snprintf(user, sizeof user, "%s/%s", slot, e->d_name);
            u64 t = 0, l = 0;
            files_of(user, &t, &l, 0);
            if (t > *total) *total = t;
            if (l > *largest) *largest = l;
        }
        closedir(d);
    }
    // (and the game's saves from its nx2-relink port, if it was one: the same game's files, kept in its port's save folder)
    const char *const ports[] = {OLD_ROOT "/" LFS_NAME "/save", ROOT "/" LFS_NAME "/save"};
    for (size_t k = 0; k < sizeof ports / sizeof *ports; k++) {
        u64 t = 0, l = 0;
        files_of(ports[k], &t, &l, 0);
        if (t > *total) *total = t;
        if (l > *largest) *largest = l;
    }
    return *total != 0;
}

// before the run: returns 1 if the saves were swapped (so put_back is to swap them out), 0 if not (nothing written). slot_no: the
// card's save slot the game plays with (cfg.slot, or cfg.selfsave when the game runs in place of itself)
static int swap_in(u64 donor, int slot_no) {
    if (exists(HOME "/nosaveswap")) {
        say("saves: <folder>/nosaveswap is there: the game saves into the donor's, and they stay there\n");
        return 0;
    }
    static FsSaveDataInfo users[16];
    const int n = donor_saves(donor, users, 16);
    if (n < 0) {
        say("saves: the system's list of saves can't be read: not swapped\n");
        return 0;
    }
    char cur[256], to[256];
    snprintf(cur, sizeof cur, "sdmc:/nx2/.donor-saves/%016llx/current", (unsigned long long)folder_of(donor));
    mkdir("sdmc:/nx2/.donor-saves", 0777);
    snprintf(to, sizeof to, "sdmc:/nx2/.donor-saves/%016llx", (unsigned long long)folder_of(donor));
    mkdir(to, 0777);
    rm_tree(cur);
    mkdir(cur, 0777);
    // every donor save copied first; one copy that isn't whole stops it all, before anything is written
    for (int k = 0; k < n; k++) {
        FsFileSystem fs;
        user_dir(to, sizeof to, cur, &users[k]);
        copy_errors = 0;
        if (R_FAILED(open_save(&users[k], 0, &fs))) copy_errors++;
        else copy_dir(&fs, "/", to, 0), fsFsClose(&fs);
        if (copy_errors) {
            say("saves: the donor's save of a user couldn't be copied whole (%d errors): not swapped, nothing written\n", copy_errors);
            return 0;
        }
    }
    // then each emptied and given the game's own from the card. All or none: if one user's can't be written whole, the ones
    // done are given back the donor's own (from the copy just made) and nothing is swapped. (Swapping some users and not others
    // left a user with the donor's own save under the game, which the next start would have copied over the game's save on the
    // card; 2026-11-28, found before any run.)
    char slot[200];
    slot_dir(slot, sizeof slot, LFS_NAME, slot_no);
    mkdir(slot, 0777);
    say("saves: slot %d (%s)\n", slot_no, slot);
    int given = 0, done = 0, failed = 0;
    for (int k = 0; k < n && !failed; k++) {
        FsFileSystem fs;
        char from[256];
        user_dir(from, sizeof from, slot, &users[k]);
        if (R_FAILED(open_save(&users[k], 1, &fs))) {
            say("saves: the donor's save of a user can't be opened to write\n");
            failed = 1;
            break;
        }
        copy_errors = 0;
        if (R_FAILED(fsFsCleanDirectoryRecursively(&fs, "/"))) copy_errors++;
        if (exists(from)) copy_in(&fs, from, "/", 0), given++;
        if (R_FAILED(fsFsCommit(&fs))) copy_errors++;
        fsFsClose(&fs);
        done = k + 1;
        if (copy_errors) {
            say("saves: the game's save of a user went into the donor's with %d errors\n", copy_errors);
            failed = 1;
        }
    }
    if (failed) {
        int rolled = 1;
        for (int k = 0; k < done; k++) {
            FsFileSystem fs;
            char was[256];
            user_dir(was, sizeof was, cur, &users[k]);
            copy_errors = 0;
            if (R_FAILED(open_save(&users[k], 1, &fs))) {
                rolled = 0;
                continue;
            }
            fsFsCleanDirectoryRecursively(&fs, "/");
            if (exists(was)) copy_in(&fs, was, "/", 0);
            if (R_FAILED(fsFsCommit(&fs))) copy_errors++;
            fsFsClose(&fs);
            if (copy_errors) rolled = 0;
        }
        if (rolled) {
            say("saves: not swapped; the donor's own put back as they were (the game saves into the donor's this time)\n");
            return 0;
        }
        // (not all could be put back: the swap is kept as done, so the next start copies them out and puts the donor's back
        // from its copy, which stays)
        say("saves: the donor's own couldn't all be put back now: the next start will (their copy is in %s)\n", cur);
        return 1;
    }
    say("saves: %d user(s) of the donor's; their saves copied to %s, and %d given the game's from the card (the rest start anew)\n",
        n, cur, given);
    return 1;
}
static void back_up_saves(u64 donor) {
    char top[128];
    snprintf(top, sizeof top, "sdmc:/nx2/.donor-saves/%016llx", (unsigned long long)folder_of(donor));
    char old[128];
    snprintf(old, sizeof old, OLD_ROOT "/.donor-saves/%016llx", (unsigned long long)folder_of(donor));
    if (exists(old) && !exists(top)) {
        say("the donor's saves were copied before, by an earlier version (%s): not again\n", old);
        return;
    }
    if (exists(top)) {
        say("the donor's saves were copied before (%s): not again\n", top);
        return;
    }
    mkdir("sdmc:/nx2/.donor-saves", 0777);
    mkdir(top, 0777);
    FsSaveDataInfoReader reader;
    if (R_FAILED(fsOpenSaveDataInfoReader(&reader, FsSaveDataSpaceId_User))) {
        say("the system's list of saves can't be read: the donor's saves are NOT copied\n");
        return;
    }
    FsSaveDataInfo info[32];
    int copied = 0;
    for (;;) {
        s64 n = 0;
        if (R_FAILED(fsSaveDataInfoReaderRead(&reader, info, 32, &n)) || n <= 0) break;
        for (s64 k = 0; k < n; k++) {
            if (folder_of(info[k].application_id) != folder_of(donor) || info[k].save_data_type != FsSaveDataType_Account) continue;
            FsSaveDataAttribute attr = {0};
            attr.application_id = info[k].application_id, attr.uid = info[k].uid, attr.save_data_type = FsSaveDataType_Account;
            attr.save_data_rank = FsSaveDataRank_Primary, attr.save_data_index = info[k].save_data_index;
            FsFileSystem fs;
            if (R_FAILED(fsOpenReadOnlySaveDataFileSystem(&fs, FsSaveDataSpaceId_User, &attr))) continue;  // (read-only: nothing written)
            char to[192];
            snprintf(to, sizeof to, "%s/%016llx%016llx", top, (unsigned long long)info[k].uid.uid[1], (unsigned long long)info[k].uid.uid[0]);
            copy_dir(&fs, "/", to, 0);
            fsFsClose(&fs);
            copied++;
        }
    }
    fsSaveDataInfoReaderClose(&reader);
    say("the donor's saves copied, read-only, to %s: %d\n", top, copied);
}

// ---------------------------------------------------------------- the game moved into the donor's place
#define STANDIN_NSO "sdmc:/switch/nx2-layered/standin.nso"  // (the service stand-in: standin_in, lfs_core.h)
// (whether the module goes in: the game's options, by default as its kind has it. standin_of, lfs_donor.h)
#define STANDIN_ON standin_of(&cfg, LFS_KIND)

// With the nx2 fork's HEN (it reads nx2.ini) the game's files needn't be moved in: kaiHEN's folder gets nx2.ini, which names
// them where they are: romfs.bin (served as the whole RomFS with Whole RomFS), romfs.layer.bin, the game's romfs/ and each mod's
// romfs/ (up to five folders, the later ones over the earlier). Only the code still moves (renames). 0: not so (another kaiHEN,
// paths=0 in donor.cfg, more folders than fit, a name nx2.ini can't hold); the files are then moved in as before.
#define NX2INI_DIRS 5
static int paths_in(const char *at) {
    if (!cfg.paths || !hen_reads_nx2ini()) return 0;
    static char dirs[NX2INI_DIRS][400], names[64][64];
    int n = 0;
    if (is_dir(HOME "/romfs")) snprintf(dirs[n++], sizeof dirs[0], "%s", HOME "/romfs");
    const int mods = mods_on_list(HOME, names, 64);
    for (int k = 0; k < mods; k++) {
        char dir[400];
        snprintf(dir, sizeof dir, HOME "/mods/%s/romfs", names[k]);
        if (!is_dir(dir)) continue;
        if (n == NX2INI_DIRS || strpbrk(names[k], ";#=\r\n") || strpbrk(HOME, ";#=")) {
            say("nx2.ini: %s, so the files are moved in instead\n", n == NX2INI_DIRS ? "more than five folders of files" :
                "a mod's name has ; # or = in it");
            return 0;
        }
        snprintf(dirs[n++], sizeof dirs[0], "%s", dir);
    }
    char path[300];
    snprintf(path, sizeof path, "%s/nx2.ini", at);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    // (paths on the card as kaiHEN reads them: "sdmc:" is taken off)
    fprintf(f, "; nx2-layered: %s's files where they are (removed at Put back)\n[romfs]\nimage = %s\nreplace = %d\n", LFS_NAME,
            HOME "/romfs.bin", cfg.whole ? 1 : 0);
    if (exists(HOME "/romfs.layer.bin")) fprintf(f, "layer = %s\n", HOME "/romfs.layer.bin");
    for (int k = 0; k < n; k++) fprintf(f, "dir = %s\n", dirs[k]);
    if (fclose(f)) {
        remove(path);
        return 0;
    }
    say("nx2.ini: the game's files named where they are (romfs.bin%s, %d folder(s) of files over it): nothing of them moved\n",
        exists(HOME "/romfs.layer.bin") ? ", its layer" : "", n);
    return 1;
}

// (folder_id: the program id the donor runs with, which names its kaiHEN folder — a Switch 2 Edition's 04, not its 01 record id;
// donor: its record, for its main.npdm's copy and its services, 0 when it is the game itself; slot: the save slot it plays
// with, 0 the console's own saves)
static int saves_on_card;  // (set by move_in: the stand-in module serves the game's saves from the card, so none are swapped)
static int move_in(u64 folder_id, u64 donor, int slot) {
    saves_on_card = 0;
    char at[256], from[256], to[256];
    snprintf(at, sizeof at, CONTENTS "/%016llx", (unsigned long long)folder_of(folder_id));
    if (!exists(HOME "/exefs/main") || !exists(HOME "/romfs.bin")) {
        say("the game's code or files aren't in " HOME " (exefs/main, romfs.bin; one romfs.bin, not parts: the card is to be exFAT)\n");
        return -1;
    }
    if (exists("sdmc:/kaihen/layeredfs/disabled")) say("NOTE: sdmc:/kaihen/layeredfs/disabled is there: kaiHEN won't serve the game\n");
    mkdir("sdmc:/kaihen", 0777);
    mkdir(CONTENTS, 0777);
    int kept = 0;
    if (exists(at)) {  // (the donor's own mods, set aside while the game is in its place)
        snprintf(to, sizeof to, "%s.kept", at);
        if (exists(to) || rename(at, to)) {
            say("%s is there (the donor's own mods) and can't be set aside: nothing moved\n", at);
            return -1;
        }
        kept = 1;
        say("the donor's own mods set aside: %s\n", to);
    }
    mkdir(at, 0777);
    FILE *f = fopen(STATE, "w");
    if (!f) {
        say("the state file can't be written: nothing moved\n");
        return -1;
    }
    fprintf(f, "%s %016llx %d\n", LFS_NAME, (unsigned long long)folder_of(folder_id), kept);
    state_folder = folder_of(folder_id), state_kept = kept;
    fclose(f);
    snprintf(to, sizeof to, "%s/exefs", at);
    if (rename(HOME "/exefs", to)) {
        say("the game's code not moved to %s\n", to);
        put_back();
        return -1;
    }
    const int by_path = paths_in(at);
    snprintf(from, sizeof from, HOME "/romfs.bin"), snprintf(to, sizeof to, "%s/romfs.bin", at);
    if (!by_path && rename(from, to)) {
        say("the game's files not moved to %s\n", to);
        put_back();
        return -1;
    }
    // (romfs.whole, as the game's setting says (Whole RomFS, Yes by default): a modified kaiHEN serves romfs.bin as the whole RomFS
    // instead of laying its files over the title's one by one, which a game of 186,000 files doesn't fit (2026-11-28). Stock kaiHEN
    // ignores the mark and lays romfs.bin over the title's as before. The game's folder may have the mark (an install put it there):
    // it is moved in; else an empty one is made. Off: none is put in, and a mark in the game's folder stays there)
    snprintf(from, sizeof from, HOME "/romfs.whole"), snprintf(to, sizeof to, "%s/romfs.whole", at);
    if (cfg.whole) {
        FILE *mark = NULL;
        if ((exists(from) && !rename(from, to)) || (!exists(to) && (mark = fopen(to, "w")) && !fclose(mark)) || exists(to))
            say("romfs.whole put in too (Whole RomFS: Yes): the files are to be served as the whole RomFS\n");
        else say("romfs.whole couldn't be put in: the files are laid over the title's\n");
    } else {
        say("Whole RomFS: No: the files are laid over the title's one by one\n");
    }
    // (the fork's two layers over a whole romfs.bin, when the game's folder has them: romfs.layer.bin, a second RomFS image such
    // as the game's update kept apart, and romfs/, loose files (mods) over both. romfs/ works with stock kaiHEN too, over
    // romfs.bin and the title's)
    snprintf(from, sizeof from, HOME "/romfs.layer.bin"), snprintf(to, sizeof to, "%s/romfs.layer.bin", at);
    if (!by_path && exists(from) && !rename(from, to)) say("romfs.layer.bin moved in too: laid over romfs.bin\n");
    snprintf(from, sizeof from, HOME "/romfs"), snprintf(to, sizeof to, "%s/romfs", at);
    if (!by_path && is_dir(from) && !rename(from, to)) say("romfs/ (loose files, mods) moved in too: laid over the game's files\n");
    // (with Whole RomFS, the modified kaiHEN also serves the title's main.npdm with the game's own system resource size, named by
    // an empty file in its exefs folder: main.npdm.srs.<8 hex digits>. Any left there before is taken out first)
    if (cfg.whole) {
        char ex[300], name[400];
        snprintf(ex, sizeof ex, "%s/exefs", at);
        DIR *d = opendir(ex);
        if (d) {
            struct dirent *e;
            while ((e = readdir(d)))
                if (!strncmp(e->d_name, "main.npdm.srs.", 14)) {
                    snprintf(name, sizeof name, "%s/%s", ex, e->d_name);
                    remove(name);
                }
            closedir(d);
        }
        snprintf(name, sizeof name, "%s/main.npdm.srs.%08x", ex, (unsigned)LFS_SRS);
        FILE *mark = fopen(name, "w");
        if (mark && !fclose(mark)) say("main.npdm's system resource size: the game's own, %u KB (served by the modified kaiHEN)\n",
                                       (unsigned)(LFS_SRS >> 10));
        else say("main.npdm's system resource size couldn't be set: the title's own is used\n");
        // (kaiHEN 20261201's name for the mark: romfs.replace. Made anew; Put back takes it out)
        snprintf(name, sizeof name, "%s/romfs.replace", at);
        mark = fopen(name, "w");
        if (!mark || fclose(mark)) say("romfs.replace couldn't be put in: kaiHEN 20261201 lays the files over the title's\n");
    }
    // (the title's main.npdm with the game's header fields, and the service stand-in: for a title other than the game itself)
    if (donor) {
        if (!npdm_made(at, donor, folder_of(folder_id), LFS_SRS, LFS_STACK, LFS_KIND == 4 ? LFS_FLAGS : -1, 0 /* (LFS_GPU: not until it is tried with a game) */) && !is_32bit(donor)) {
            say("a 32-bit game in a 64-bit title's place needs the title's main.npdm made 32-bit, and it couldn't be: nothing started\n");
            put_back();
            return -1;
        }
        // (the module is 64-bit code: a 32-bit game's process can't load it)
        if (STANDIN_ON) {
            // (the saves straight from the card: the module opens the card through kaiHEN 20261201's RO; Donor options)
            char sv[300] = "";
            if (cfg.sdsaves && slot && hen_serves_npdm()) {
                slot_dir(sv, sizeof sv, LFS_NAME, slot);
                mkdirs_for(sv);  // (its parents)
                mkdir(sv, 0777);
            } else if (slot) {
                say(cfg.sdsaves ? "saves: straight from the card needs kaiHEN 20261201 or later: swapped with the title's instead\n"
                                : "Saves on the card: No (Donor options): swapped with the title's, as before\n");
            }
            saves_on_card = standin_in(at, STANDIN_NSO, title_services(donor), sv[0] ? sv : NULL, LFS_TITLE) == 2;
            if (sv[0] && !saves_on_card) say("saves: the module on the card can't serve them (an earlier one?): swapped with the title's instead\n");
        }
        else say(LFS_KIND == 4 ? "the service stand-in isn't put in a 32-bit game (it is 64-bit code): a service the title doesn't allow is refused\n"
                               : "Service stand-ins: No: a service the title doesn't allow is refused, as the console does, and the "
                                 "saves are swapped with the title's\n");
    }
    // (the name filter without its service: when the game has a copy of its sdk made so (tools/layered.py, ngc_sdk) and its Donor
    // options say so (the default), that copy is moved in as the game's sdk, and the game's own set aside as sdk.nx2 beside it;
    // only renames on the card. Put back moves them back (stand_in_out, lfs_core.h).)
    char ngc_sdk[300], sdk[400], aside[400];
    snprintf(ngc_sdk, sizeof ngc_sdk, HOME "/ngc-sdk.nso");
    snprintf(sdk, sizeof sdk, "%s/exefs/sdk", at), snprintf(aside, sizeof aside, "%s/exefs/sdk.nx2", at);
    if (cfg.ngc && exists(ngc_sdk) && exists(sdk) && !exists(aside)) {
        if (rename(sdk, aside)) say("the name filter couldn't be put in (the game's sdk wasn't set aside): the console's is used\n");
        else if (rename(ngc_sdk, sdk)) {
            rename(aside, sdk);  // (back as it was)
            say("the name filter couldn't be put in: the console's is used\n");
        } else say("the name filter: the game's sdk with a filter that needs no service (Donor options: Name filter stand-in)\n");
    }
    // (the mods turned on, from the game's folder of them: moved in over its files, and back at Put back; lfs_core.h)
    mods_in(HOME, at, by_path);
    say("the game's code and files are in %s\n", at);
    return 0;
}

int main(int argc, char **argv) {
    (void)argc, (void)argv;
    mkdir("sdmc:/nx2", 0777);
    mkdir(HOME, 0777);
    log_file = fopen(HOME "/layered-log.txt", "w");
    say("%s (%016llx), %s, by kaiHEN's LayeredFS\n", LFS_NAME, (unsigned long long)LFS_TITLE, kind_name(LFS_KIND));
    pad_start();
    const int b_held = (padGetButtons(&pad) & HidNpadButton_B) != 0;
    lfs_said = prog_said, lfs_copied = prog_file;  // (the progress on screen, from here until the settings)
    prog_step(0);  // (B held as it opens: the settings, even if not asked for)
    FILE *me = fopen(HOME "/direct.txt", "w");  // (which game this folder's direct program is, for Donor options)
    if (me) fprintf(me, "%016llx %d %s\nsave %llu %llu\naspace %d\nsrs %u\n", (unsigned long long)LFS_TITLE, LFS_KIND, LFS_DISPLAY, LFS_SAVE, LFS_JOURNAL, LFS_ASPACE, LFS_SRS),
                fclose(me);
    // (the same game already in the place of the title the homebrew menu runs over: kaiHEN 20261130.1 and later holds that title's
    // folder while it runs, so nothing in it can be moved out. It is started as it is, with the saves already swapped in; a
    // different title or slot asks for the homebrew menu over another title)
    u64 running = 0;
    svcGetInfo(&running, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0);
    char st_game[64] = {0};
    u64 st_folder = 0;
    int st_saves = 0, st_slot = 1;
    // (put back first all the same, as any start does, so that changed settings and mods apply. Only when that can't be done, the
    // title's files in use, is the game started as it is in place)
    int in_place = state_read(STATE, st_game, sizeof st_game, &st_folder, &st_saves, &st_slot) && !strcmp(st_game, LFS_NAME) &&
                   st_folder == folder_of(running);
    if (in_place && put_back() == 0) in_place = 0;
    else if (in_place)
        say("already in place of %016llx, the title the homebrew menu runs over (slot %d), and its files can't be moved while it "
            "runs: started as it is (the settings and mods of the earlier start)\n", (unsigned long long)st_folder, st_slot);
    if (!in_place && put_back() < 0) {
        say("what an earlier start moved couldn't all be put back: nothing more is done\n");
        char og[64] = {0};
        u64 of = 0;
        int os = 0, osl = 1;
        if (state_read(STATE, og, sizeof og, &of, &os, &osl) && of == folder_of(running)) {
            static char why[600];
            snprintf(why, sizeof why, "%s is still in place of the title the homebrew menu was opened over (%016llx), and that "
                     "title's files can't be moved while it runs. Close it (HOME, then X), open the homebrew menu over another "
                     "title, and open this again.", og, (unsigned long long)of);
            message('!', "Open the homebrew menu over another title", why, LOGNOTE);
            goto end;
        }
        message('!', "An earlier game is still in place", "What an earlier start moved couldn't all be put back, so nothing "
                "more is done. Open Put back and restore saves (in the homebrew menu), then this again.", LOGNOTE);
        goto end;
    }
    if (flow_busy()) {
        say("nx2-flow has a game in a title's place (" FLOW_STATE "): nothing is done\n");
        message('!', "nx2-flow has a game in place", "nx2-flow has a game in a title's place, with that title's saves swapped. "
                "Open nx2-flow first (it puts its game back when it starts), then open this again.", LOGNOTE);
        goto end;
    }
    // this game's files, kept by an earlier version in /nx2-relink/<name>/: moved here (/nx2/<name>/) if the user says so. Only
    // this game's: Donor options looks at every game's.
    int show = 0;
    char old_list[300];
    if (old_left(LFS_NAME, old_list, sizeof old_list) && !old_busy(LFS_NAME)) {
        static char body0[800];
        snprintf(body0, sizeof body0, "An earlier version kept this game's files in /nx2-relink/" LFS_NAME "/: %s. nx2-layered keeps "
                 "them in /nx2/" LFS_NAME "/. Move them there now? They are renamed on the card: it is quick, nothing is copied.", old_list);
        const char *note = exists(OLD_ROOT "/" LFS_NAME "/port.json") && strstr(old_list, "romfs.bin")
                               ? "This game's nx2-relink port uses the same romfs.bin: once it is moved, the port won't find it "
                                 "(install the port again to use it)."
                               : NULL;
        screen_open();
        if (ask_yes('p', LFS_DISPLAY, body0, note, "Move them", "Not now")) {
            const int bad = old_move(LFS_NAME);
            say("this game's files from /nx2-relink/: %s\n", bad ? "NOT all moved" : "moved");
        } else
            say("this game's files from /nx2-relink/: left there (not now)\n");
        show = 1;  // (and the settings are shown, whatever they say: what is missing is said there)
    }
    cfg_read(LFS_NAME, &cfg);
    say("Donor options: %s%s; the game itself %s\n", (const char *[]){"automatic", "the title it is opened over", "at random", "one title"}[cfg.mode],
        cfg.mode == MODE_TITLE ? "" : "", cfg.self ? "may be its own donor" : "is never its own donor");
    if (cfg.mode == MODE_TITLE) say("  the title chosen: %016llx\n", (unsigned long long)cfg.title);
    prog_step(1);
    if (R_FAILED(nsInitialize())) {
        say("the console's list of games (ns) can't be read: nothing done\n");
        message('!', "The console's list of games can't be read", "Nothing was done.", LOGNOTE);
        goto end;
    }
    titles_read();
    if (!need_save && !need_journal && has(LFS_TITLE) && nacp_save_sizes(LFS_TITLE, &need_save, &need_journal))
        say("the game's save, as its installed copy's control data asks: %llu KB, journal %llu KB\n", (unsigned long long)(need_save >> 10),
            (unsigned long long)(need_journal >> 10));
    // (no control data told it: the game's dump had none, as a NUP of the kind without it, and it isn't installed. Before, nothing
    // was checked then, and nothing said: a game whose first save was larger than the donor's journal closed with an error as it
    // saved, with no warning (2026-11-29). Its saves on the card, of any slot, now tell a least, and if there are none it is said)
    if (!need_save && !need_journal) {
        u64 total = 0, largest = 0;
        if (card_save_sizes(&total, &largest)) {
            const u64 mb = 1ull << 20;
            need_save = ((total * 2 + mb - 1) / mb) * mb;  // (twice what is there: room to grow)
            need_journal = ((total + total / 2 + mb - 1) / mb) * mb;  // (a whole rewrite of what is there, and half again)
            lfs_save_note = 1;
            say("the game's save isn't told by any control data; from its saves on the card (%llu KB, the largest file %llu KB): taken "
                "as %llu KB, journal %llu KB\n", (unsigned long long)(total >> 10), (unsigned long long)(largest >> 10),
                (unsigned long long)(need_save >> 10), (unsigned long long)(need_journal >> 10));
        } else {
            lfs_save_note = 2;
            say("the game's save isn't told by any control data, and it has no saves on the card: its size isn't known\n");
        }
    }
    svcGetInfo(&host, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0);
    if ((host >> 56) == 0x04 && has(base01(host))) host = base01(host);  // (an enhanced edition: its 01 record)
    lfs_host = host;
    lfs_aspace = LFS_ASPACE;
    lfs_bits_swap = LFS_KIND == 4 && LFS_FLAGS >= 0 && hen_serves_npdm();
    if (lfs_bits_swap) say("kaiHEN 20261201 or later: this 32-bit game may run in place of a 64-bit title too, made 32-bit by its main.npdm\n");
    lfs_srs = cfg.whole ? 0 : LFS_SRS;  // (with Whole RomFS the modified kaiHEN gives the game its own size: no title is left out)
    lfs_self = LFS_TITLE;
    say("titles on the console (with any game card it knows): %d; this program was started over %016llx\n", lfs_n, (unsigned long long)host);
    // The settings, before anything is moved: unless "don't show this again" was checked (then B held shows them). Whatever keeps
    // the game from starting (a file missing, no title to run it in place of, the title's save too small) shows them again, with
    // the reason, checked or not: they can be changed there and + tried again.
    prog_st[1] = 2, prog_on = 0;  // (the settings, if shown, draw themselves; the progress takes up again after them)
    static Game g;
    // (saves served from the card by the stand-in module: the title's save is never written, so its size doesn't matter: no
    // title is left out for a small save, nothing is warned of and no enlarging is offered. Seen again after the settings, where
    // the stand-in can be turned off)
    const u64 own_save = need_save, own_journal = need_journal;
    const int own_note = lfs_save_note;
    int card_was = -1;
#define NEED_NOW()                                                                                                             \
    do {                                                                                                                       \
        const int card = cfg.sdsaves && STANDIN_ON && exists(STANDIN_NSO) && hen_serves_npdm();             \
        if (card != card_was) {                                                                                                \
            card_was = card;                                                                                                   \
            need_save = card ? 0 : own_save, need_journal = card ? 0 : own_journal, lfs_save_note = card ? 0 : own_note;      \
            g.save = need_save, g.journal = need_journal;                                                                      \
            if (card) say("saves on the card: the title's save size doesn't matter (it isn't written)\n");                    \
        }                                                                                                                      \
    } while (0)
    NEED_NOW();
    snprintf(g.folder, sizeof g.folder, "%s", LFS_NAME);
    snprintf(g.name, sizeof g.name, "%s", LFS_DISPLAY);
    g.title = LFS_TITLE, g.kind = LFS_KIND, g.save = need_save, g.journal = need_journal, g.srs = LFS_SRS;
    screen_mark = 'p';
    static char reason[700];
    reason[0] = 0;
    u64 donor = 0, warned = 0, warned_bits = 0, bits_yes = 0, warned_svc = 0;  // (bits_yes: the donor the red question was answered yes for)  // (warned: the donor whose small save was said; + then starts it all the same)
    char dname[256] = {0};
    for (;;) {
        if (cfg.ask || b_held || show || reason[0]) {
            g.cfg = cfg;
            screen_open();
            const int go = settings_screen(&g, 1, reason[0] ? reason : NULL);
            cfg = g.cfg;
            NEED_NOW();
            say("settings shown%s: %s; slot %d%s\n", reason[0] ? " (it couldn't start)" : b_held && !cfg.ask ? " (B held)" : "",
                go ? "started" : "left, nothing started", cfg.slot, cfg.ask ? "" : "; not to be shown again");
            if (cfg.selfsave) say("  in place of itself: save slot %d\n", cfg.selfsave);
            else say("  in place of itself: the console's own saves\n");
            if (!go) {
                screen_close();
                nsExit();
                goto end;
            }
            show = 1;  // (shown once: shown again on the next round too, with what happened)
        }
        reason[0] = 0;
        char miss[300];
        if (!in_place && game_missing(LFS_NAME, miss, sizeof miss)) {  // (in place already: its files are in the title's place)
            say("not started: %s is missing\n", miss);
            snprintf(reason, sizeof reason, "Couldn't start: %s isn't on the card. Install the game again (nx2layered.py install), "
                     "or move its files there.", miss + 5);
            continue;
        }
        donor = pick();
        if (!donor) {
            say("no donor: %s\n", why);
            snprintf(reason, sizeof reason, "Couldn't start: %s", why);
            continue;
        }
        name_of(donor, dname, sizeof dname);
        if (!dname[0]) snprintf(dname, sizeof dname, "the title %016llx", (unsigned long long)donor);
        u64 sz = 0, jn = 0;
        if (LFS_KIND == 4 && !is_self(donor) && donor != warned_bits && !is_32bit(donor) && !(lfs_bits_swap && !bits_unknown(donor))) {  // (a title whose kind can't be read)
            warned_bits = donor;
            say("the donor's kind can't be read: it may be 64-bit\n");
            snprintf(reason, sizeof reason, "Careful: whether %s is a 32-bit game can't be read on this console. This game is 32-bit, "
                     "and runs only in place of a 32-bit title: in place of a 64-bit one it won't start (the console closes it with an "
                     "error; nothing is damaged, and Put back and restore saves puts everything back). + starts it all the same.", dname);
            continue;
        }
        if (LFS_KIND == 4 && !is_self(donor) && !is_32bit(donor) && !(lfs_bits_swap && !bits_unknown(donor)) && donor != bits_yes &&
            !(bits_asked(dname) && (bits_yes = donor))) {  // (the yellow note passed: red, once more)
            say("not started: the donor's kind can't be read, and the second question was answered no\n");
            warned_bits = 0;
            snprintf(reason, sizeof reason, "Not started. Choose a title you know is a 32-bit game (or this game itself, if it is "
                     "installed or its card is in), in \"The chosen title\".");
            continue;
        }
        if (!is_self(donor) && donor != warned && (need_save || need_journal) && save_sizes(donor, &sz, &jn) && (sz < need_save || jn < need_journal)) {
            warned = donor, enlarge_target = donor;
            say("the donor's save is smaller than the game's: %llu/%llu KB, journal %llu/%llu KB\n", (unsigned long long)(sz >> 10),
                (unsigned long long)(need_save >> 10), (unsigned long long)(jn >> 10), (unsigned long long)(need_journal >> 10));
            snprintf(reason, sizeof reason, "Careful: %s's save (%llu KB, journal %llu KB) is smaller than this game's asks for (%llu KB, "
                     "journal %llu KB). The game saves into it and can't make it larger: saving may fail, or the game may close when "
                     "it saves. Y enlarges it (it asks first); + starts it all the same; or choose another title above.", dname, (unsigned long long)(sz >> 10),
                     (unsigned long long)(jn >> 10), (unsigned long long)(need_save >> 10), (unsigned long long)(need_journal >> 10));
            continue;
        }
        // (the services the game uses that the title doesn't allow its process: it runs with that title's main.npdm, and is refused
        // them, which may close it when it uses one. Said once for the title, as the save; not known when its main.npdm can't be
        // read, as a game card that isn't in)
        const char *allowed = is_self(donor) ? NULL : title_services(donor);
        // (ngc:u not needed with the game's sdk whose name filter needs no service, when it has one and Donor options say so)
        static char allowed_ngc[1100];
        if (allowed && cfg.ngc && exists(HOME "/ngc-sdk.nso")) {
            snprintf(allowed_ngc, sizeof allowed_ngc, "%s ngc:u", allowed);
            allowed = allowed_ngc;
        }
        static char missing_svc[400];
        // (with the service stand-in on, a refused service doesn't close the game: not warned of)
        static char with_standin[1400];
        if (allowed && STANDIN_ON && exists(STANDIN_NSO))
            allowed = standin_allowed(allowed, LFS_SERVICES, with_standin, sizeof with_standin);
        if (allowed && donor != warned_svc && services_missing(LFS_SERVICES, allowed, missing_svc, sizeof missing_svc)) {
            warned_svc = donor;
            say("services the game uses that %016llx doesn't allow: %s\n", (unsigned long long)donor, missing_svc);
            snprintf(reason, sizeof reason, "Careful: %s doesn't allow services this game uses: %s. The game runs with that title's "
                     "permissions, so it is refused them, and it may close with an error when it uses one (ngc:u, for one, is the "
                     "check of a name as it is entered). + starts it all the same; or choose another title above.", dname, missing_svc);
            continue;
        }
        // (its size not known at all: said once, as above, for the title it is to save into)
        if (!is_self(donor) && donor != warned && lfs_save_note == 2) {
            warned = donor;
            u64 sz = 0, jn = 0;
            char has_[96] = "";
            if (save_sizes(donor, &sz, &jn)) snprintf(has_, sizeof has_, " (%llu KB, journal %llu KB)", (unsigned long long)(sz >> 10),
                                                      (unsigned long long)(jn >> 10));
            // (Y is offered too, to a size large enough for most games, as no size of the game's own can be: the settings enlarge
            // the title's save to g.save and g.journal; a part already larger is left as it is)
            const u64 mb = 1ull << 20, guess = 32 * mb, jguess = 16 * mb;
            g.save = sz > guess ? sz : guess, g.journal = jn > jguess ? jn : jguess;
            if (sz < guess || jn < jguess) enlarge_target = donor;
            say("the game's save size isn't known: said before it starts (Y offered: %llu KB, journal %llu KB)\n",
                (unsigned long long)(g.save >> 10), (unsigned long long)(g.journal >> 10));
            snprintf(reason, sizeof reason, "Careful: how large a save this game needs isn't known (its dump has no control data, and it "
                     "has no saves on the card yet). It saves into %s's%s: if that is too small, the game closes with an error when it "
                     "saves. Y enlarges it to %llu MB, journal %llu MB, which most games fit in (it asks first); + starts it all the "
                     "same; or choose a title with a larger save above.", dname, has_, (unsigned long long)(g.save >> 20),
                     (unsigned long long)(g.journal >> 20));
            continue;
        }
        break;
    }
    screen_close();
    prog_step(2);
    const u64 run = run_id(donor);
    const int card_out = !usable(donor);  // (its game card isn't in, or it isn't downloaded: it can't be started from here)
    nsExit();
    if (is_self(donor)) {  // (in its own place, the game gets its installed copy's update: the two versions, side by side)
        char inst[0x20] = {0};
        if (control_of(donor, NsApplicationControlSource_CacheOnly) || control_of(donor, NsApplicationControlSource_Storage))
            snprintf(inst, sizeof inst, "%.15s", ctl->nacp.display_version);
        say("versions: the game's code and files are %s; its installed copy is %s%s\n", LFS_VERSION[0] ? LFS_VERSION : "(not known)",
            inst[0] ? inst : "(not known)", LFS_VERSION[0] && inst[0] && strcmp(LFS_VERSION, inst) ? " -- they differ: what the game reads "
            "of its installed copy (its update's data, add-on content) may not match" : "");
    }
    say("the donor: %016llx, %s (runs as %016llx)%s%s\n", (unsigned long long)donor, dname, (unsigned long long)run,
        is_self(donor) ? " (the game itself)" : "", card_out ? "; its game card isn't in" : "");
    // the save slot the game plays with: the card's in the donor's. In its own place (its installed copy) the console's saves are
    // its own, and used as they are unless the settings chose a slot (cfg.selfsave): then they are swapped as any donor's are,
    // the console's own copied aside first and put back after
    const int use_slot = is_self(donor) ? cfg.selfsave : cfg.slot;
    // (the slot it is in place with: the one swapped in, or the one the module serves from the card)
    const int st_card = in_place && state_card(STATE);
    const int st_used = st_saves || st_card ? st_slot : 0;
    if (in_place && st_card) {
        // (its saves aren't swapped, so the module must still be in its code: the put back tried above may have taken it out
        // before the title's folder refused the rest. Without it the game would save into the title's own)
        char ex[300], name[64];
        int there = 0;
        snprintf(ex, sizeof ex, CONTENTS "/%016llx/exefs", (unsigned long long)st_folder);
        for (int k = 0; k <= 9 && !there; k++) {
            snprintf(name, sizeof name, "subsdk%d.stub.nx2", k);
            if (!listed_in(ex, name)) continue;
            snprintf(name, sizeof name, "subsdk%d", k);
            there = listed_in(ex, name);
        }
        if (!there) {
            say("not started: in place already with its saves on the card, and the module that serves them is no longer in its code\n");
            message('!', "It can't be started as it is", "This game is in place of the title the homebrew menu was opened over, with its "
                    "saves on the card, and part of it was already taken out. Close this title (HOME, then X), open the homebrew menu "
                    "over another title, and open this again.", LOGNOTE);
            goto end;
        }
    }
    if (in_place && (folder_of(run) != st_folder || use_slot != st_used)) {
        say("not started: in place of %016llx already (slot %d), and another title or slot was chosen\n", (unsigned long long)st_folder,
            st_used);
        static char why2[700];
        snprintf(why2, sizeof why2, "%s is in place of the title the homebrew menu was opened over already (its slot %d), and that "
                 "title's files can't be moved while it runs. To start it as it is, choose that title and slot. To change them: "
                 "close this title (HOME, then X), open the homebrew menu over another title, and open this again.", LFS_DISPLAY,
                 st_saves ? st_slot : 0);
        message('!', "It is already in place", why2, LOGNOTE);
        goto end;
    }
    if (in_place) {
        say(st_card ? "in place already: nothing moved, its saves served from the card\n"
                    : "in place already: nothing moved, the saves already swapped in\n");
    } else {
    if (use_slot) back_up_saves(donor);
    if (move_in(run, is_self(donor) ? 0 : donor, use_slot) < 0) {
        message('!', "The game couldn't be put in place", "Its code or files couldn't be moved (the game's files are to be one "
                "romfs.bin, on an exFAT card). Nothing was started.", LOGNOTE);
        goto end;
    }
    if (use_slot && saves_on_card) {
        // (served from the card by the module: nothing swapped, so nothing to swap back; the state says no saves)
        FILE *st = fopen(STATE, "w");
        if (st) {
            // (no saves swapped, and a 7th field: they are on the card. Put back reads six and swaps nothing)
            fprintf(st, "%s %016llx %d %016llx %d %d 1\n", LFS_NAME, (unsigned long long)state_folder, state_kept,
                    (unsigned long long)folder_of(donor), 0, use_slot);
            fclose(st);
        }
        char sv[300];
        slot_dir(sv, sizeof sv, LFS_NAME, use_slot);
        say("saves: slot %d (%s), read and written there by the game itself; the title's own saves are left as they are\n", use_slot, sv);
    } else if (use_slot) {
        prog_step(3);
        const int swapped = swap_in(donor, use_slot);
        FILE *st = fopen(STATE, "w");
        if (st) {
            fprintf(st, "%s %016llx %d %016llx %d %d\n", LFS_NAME, (unsigned long long)state_folder, state_kept,
                    (unsigned long long)folder_of(donor), swapped, use_slot);
            fclose(st);
        } else if (swapped) {
            say("saves: the state file can't be written: the swapped saves would not be put back. Open Put back and restore saves\n");
        }
    } else {
        say("saves: the console's own (the game runs in place of itself; no slot chosen for that): nothing swapped\n");
    }
    }  // (not in place already)
    char body[1200];
    if (card_out) {
        // (in this order: a card taken out or put in while the title under the homebrew menu runs closes it with an error)
        snprintf(body, sizeof body, "%s is set up in place of %s, which isn't here now. In this order:\n"
                 "1.  Close this title: press + here, then HOME, then X. Don't take any game card out before it is closed.\n"
                 "2.  Insert the game card of %s (or download it, if it isn't a card's).\n"
                 "3.  Start %s from HOME: it starts %s.", LFS_DISPLAY, dname, dname, dname, LFS_DISPLAY);
        // (what the console said of it, for a report: a digital game taken as not here is a false positive)
        nsInitialize();
        card_check(donor, HOME "/card-check.txt");
        nsExit();
        static char note[700];
        snprintf(note, sizeof note, "If %s is a digital game (downloaded) and you still see this, it is a false positive: close this "
                 "title and open %s, which starts %s; and please send /nx2/" LFS_NAME "/card-check.txt with a report. To undo all "
                 "of this instead, open Put back and restore saves.", dname, dname, LFS_DISPLAY);
        message('!', "Close this, then insert the game card", body, note);
        goto end;
    }
    // started: the title this was started over, again (its program restarted), or another
    prog_st[2] = prog_st[3] = 2;
    prog_draw(1);
    prog_on = 0, lfs_said = NULL, lfs_copied = NULL;
    screen_close();
    Result rc;
    if (folder_of(donor) == folder_of(host)) {
        rc = appletRestartProgram(NULL, 0);
        say("the program restarted (the same title): %x\n", rc);
        if (R_FAILED(rc)) rc = appletRequestLaunchApplication(donor, NULL), say("  asked to start it instead: %x\n", rc);
    } else {
        rc = appletRequestLaunchApplication(donor, NULL);
        say("asked the system to start %016llx: %x\n", (unsigned long long)donor, rc);
    }
    if (R_FAILED(rc)) {
        say("not started: the game stays in the donor's place\n");
        snprintf(body, sizeof body, "%s is set up in place of %s, which couldn't be started from here. In this order:\n"
                 "1.  Close this title: press + here, then HOME, then X.\n"
                 "2.  Start %s from HOME: it starts %s.", LFS_DISPLAY, dname, dname, LFS_DISPLAY);
        message('p', "Close this title and open the other", body, "To undo it instead, open Put back and restore saves.");
        goto end;
    }
    say("done: this program ends, the system starts the donor\n");
    if (log_file) fclose(log_file);
    svcExitProcess();
end:
    if (log_file) fclose(log_file);
    return 0;
}
