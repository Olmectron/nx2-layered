// Donor options: for each game with a direct program on the card (/nx2/<game>/direct.txt), which title it runs in place
// of (lfs_donor.h): automatic, the title the homebrew menu is opened over, one at random, or one chosen from the titles of the
// kind it takes; and whether it may run in place of its own installed copy. Saved in /nx2/<game>/donor.cfg as soon as a
// choice is made; the direct program reads it the next time it starts. Nothing else is written.
#include "lfs_core.h"
#include "lfs_donor.h"
#include "lfs_screen.h"
#include "lfs_settings.h"

static Game games[48];
static int n_games;

static void read_games(void) {
    n_games = 0;
    DIR *d = opendir("sdmc:/nx2");
    struct dirent *e;
    while (d && (e = readdir(d)) && n_games < 48) {
        if (e->d_name[0] == '.') continue;
        char p[320], line[256];
        snprintf(p, sizeof p, "sdmc:/nx2/%s/direct.txt", e->d_name);
        FILE *f = fopen(p, "r");
        if (!f) continue;
        Game *g = &games[n_games];
        memset(g, 0, sizeof *g);
        unsigned long long t = 0;
        int kind = 0, at = 0;
        if (fgets(line, sizeof line, f) && sscanf(line, "%llx %d %n", &t, &kind, &at) >= 2 && kind >= 1 && kind <= 4) {
            line[strcspn(line, "\r\n")] = 0;
            snprintf(g->folder, sizeof g->folder, "%.63s", e->d_name);
            snprintf(g->name, sizeof g->name, "%s", at ? line + at : e->d_name);
            g->title = t, g->kind = kind;
            cfg_read(g->folder, &g->cfg);
            unsigned long long sv = 0, jn = 0;
            if (fgets(line, sizeof line, f) && sscanf(line, "save %llu %llu", &sv, &jn) == 2) g->save = sv, g->journal = jn;
            g->aspace = -1;
            if (fgets(line, sizeof line, f)) sscanf(line, "aspace %d", &g->aspace);
            g->srs = 0;
            if (fgets(line, sizeof line, f)) sscanf(line, "srs %u", &g->srs);
            n_games++;
        }
        fclose(f);
    }
    if (d) closedir(d);
}

static void oheader(const char *sub, const char *step) { header('g', "Donor options", sub, step); }


// Every game's files an earlier version kept in /nx2-relink/ (and the donors' saves it copied), moved to /nx2/ if the user says so.
static void move_old(void) {
    static char names[32][64], list[700];
    int n = 0;
    DIR *d = opendir(OLD_ROOT);
    struct dirent *e;
    while (d && (e = readdir(d)) && n < 32)
        if (e->d_name[0] != '.' && old_left(e->d_name, NULL, 0) && !old_busy(e->d_name)) snprintf(names[n++], 64, "%.63s", e->d_name);
    if (d) closedir(d);
    const int saves = is_dir(OLD_ROOT "/.donor-saves");
    if (!n && !saves) return;
    list[0] = 0;
    for (int k = 0; k < n; k++)
        if (strlen(list) + strlen(names[k]) + 3 < sizeof list) strcat(list, k ? ", " : ""), strcat(list, names[k]);
    static char body[1200];
    snprintf(body, sizeof body, "An earlier version kept files in /nx2-relink/: %s%s%s. nx2-layered keeps them in /nx2/. Move them "
             "there now? They are renamed on the card: it is quick, nothing is copied. A port of nx2-relink that shares a game's "
             "romfs.bin won't find it afterwards (install the port again to use it).", n ? "the games " : "", list,
             saves ? (n ? "; and the copies of the donors' saves" : "the copies of the donors' saves") : "");
    if (!ask_yes('g', "Donor options", body, exists(OLD_STATE) ? "A game is still in a donor's place from that version: it stays "
                 "until Put back and restore saves puts it back." : NULL, "Move them", "Not now"))
        return;
    for (int k = 0; k < n; k++) old_move(names[k]);
    if (saves) {  // (each donor's folder, one by one: a donor's already in /nx2/ stays where it is)
        mkdir(ROOT, 0777);
        mkdir(ROOT "/.donor-saves", 0777);
        DIR *s = opendir(OLD_ROOT "/.donor-saves");
        char from[300], to[300];
        for (int guard = 0; s && guard < 256; guard++) {
            e = readdir(s);
            if (!e) break;
            if (e->d_name[0] == '.') continue;
            snprintf(from, sizeof from, OLD_ROOT "/.donor-saves/%s", e->d_name);
            snprintf(to, sizeof to, ROOT "/.donor-saves/%s", e->d_name);
            if (!exists(to)) rename(from, to);
        }
        if (s) closedir(s);
        rmdir(OLD_ROOT "/.donor-saves");  // (only if it is empty now)
    }
}

int main(int argc, char **argv) {
    (void)argc, (void)argv;
    pad_start();
    screen_open();
    header('g', "Donor options", "nx2-layered - games started through kaiHEN's LayeredFS", NULL);
    text_mid(W / 2, 340, "Reading the card and the console's titles...", 3, C_TEXT);
    present();
    move_old();
    const int have_ns = R_SUCCEEDED(nsInitialize());
    if (have_ns) titles_read();
    svcGetInfo(&lfs_host, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0);  // (the title this runs over: running, so it is here)
    read_games();
    int at = 0, top = 0;
    while (appletMainLoop()) {
        const u64 b = pressed();
        if (b & HidNpadButton_Plus) break;
        if (n_games && (b & HidNpadButton_AnyUp)) at = (at + n_games - 1) % n_games;
        if (n_games && (b & HidNpadButton_AnyDown)) at = (at + 1) % n_games;
        if (n_games && have_ns && (b & HidNpadButton_A)) settings_screen(&games[at], 0, NULL);
        oheader("nx2-layered - which title each game runs in place of", NULL);
        if (!have_ns) text(48, 116, "The console's list of titles can't be read: nothing can be chosen.", 2, C_BAD, 0);
        if (!n_games)
            text_wrap(48, 150, "No game on this card has a direct program yet (nx2layered.py install, or open its program once). "
                      "Its options show here then.", 2, C_TEXT, 96, 32);
        const int rows = 7;
        if (at < top) top = at;
        if (at >= top + rows) top = at - rows + 1;
        int y = 120;
        for (int k = top; k < n_games && k < top + rows; k++, y += 72) {
            const Game *g = &games[k];
            round_box(48, y, W - 96, 62, 12, k == at ? C_CARD_HI : C_CARD);
            if (k == at) fill(48, y + 12, 6, 38, C_ACCENT);
            text(72, y + 10, g->name, 2, C_TEXT, 60);
            char m[160], s[260];
            mode_text(g, m, sizeof m);
            snprintf(s, sizeof s, "%s  -  donor: %s  -  slot %d%s%s", kind_name(g->kind), m, g->cfg.slot,
                     g->cfg.self ? "" : "  -  never itself", g->cfg.ask ? "" : "  -  starts at once");
            text(72, y + 36, s, 2, C_DIM, 96);
        }
        footer(n_games ? "A  Options      +  Exit      Up/Down  Move" : "+  Exit");
        present();
    }
    if (have_ns) nsExit();
    screen_close();
    return 0;
}
