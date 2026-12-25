/* 2K27 all-in-one. Every run scans into LOGS. ROOT/target.txt names the game folder.
   Create ROOT/apply to install ROOT/files, or ROOT/restore to undo. */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef ROOT
#define ROOT "/data/2k27mods"
#endif
#ifndef LOGS
#define LOGS "/data/logs_2k"
#endif
#ifndef HUNT
#define HUNT "/data", "/user", "/mnt", "/system_data"
#endif
#define P 1024
#define MARK ".2knew"

static char target[P];
static int done, failed;

static int join(char *out, const char *a, const char *b) {
    return snprintf(out, P, "%s/%s", a, b) < P ? 0 : -1;
}

static void parents(const char *path) {
    char t[P];
    snprintf(t, P, "%s", path);
    for (char *s = t + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(t, 0777); *s = '/'; }
}

/* copy via temp file so a failed copy never leaves a half-written file */
static int copy(const char *src, const char *dst) {
    static char buf[1 << 16];
    char tmp[P];
    if (snprintf(tmp, P, "%s.tmp", dst) >= P) return -1;
    parents(dst);
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(tmp, "wb");
    if (!out) { fclose(in); return -1; }
    size_t n;
    int bad = 0;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { bad = 1; break; }
    bad |= ferror(in);
    fclose(in);
    bad |= fclose(out);
    if (bad || rename(tmp, dst)) { unlink(tmp); return -1; }
    return 0;
}

static int apply(const char *src, const char *rel) {
    char dst[P], bak[P], mark[P];
    if (join(dst, target, rel) || join(bak, ROOT "/backup", rel) ||
        snprintf(mark, P, "%s" MARK, bak) >= P) return -1;
    if (access(bak, F_OK) && access(mark, F_OK)) {
        if (!access(dst, F_OK)) {
            if (copy(dst, bak)) return -1;
        } else {
            parents(mark);
            FILE *m = fopen(mark, "w");
            if (!m || fclose(m)) return -1;
        }
    }
    return copy(src, dst);
}

static int restore(const char *src, const char *rel) {
    char dst[P];
    if (join(dst, target, rel)) return -1;
    size_t n = strlen(dst), m = strlen(MARK);
    if (n > m && !strcmp(dst + n - m, MARK)) {
        dst[n - m] = 0;
        if (!access(dst, F_OK) && unlink(dst)) return -1;
    } else if (copy(src, dst)) return -1;
    return unlink(src);
}

static void walk(const char *base, const char *rel, int (*fn)(const char *, const char *)) {
    char dir[P];
    if (*rel ? join(dir, base, rel) : snprintf(dir, P, "%s", base) >= P) { failed++; return; }
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char r[P], full[P];
        struct stat st;
        if (snprintf(r, P, "%s%s%s", rel, *rel ? "/" : "", e->d_name) >= P ||
            join(full, base, r) || lstat(full, &st)) { failed++; continue; }
        if (S_ISDIR(st.st_mode)) walk(base, r, fn);
        else if (S_ISREG(st.st_mode)) {
            if (fn(full, r)) { printf("FAIL %s\n", r); failed++; }
            else { printf("ok   %s\n", r); done++; }
        }
    }
    closedir(d);
}

static FILE *csv;
static long files, errors;
static unsigned long long bytes;

static void fail(const char *path) {
    errors++;
    fprintf(csv, "ERROR,\"%s\",0,\"%s\"\n", path, strerror(errno));
}

static void scan(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) { fail(dir); return; }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[P];
        struct stat st;
        if (snprintf(p, P, "%s/%s", dir, e->d_name) >= P || lstat(p, &st)) { fail(dir); continue; }
        if (S_ISDIR(st.st_mode)) scan(p);
        else if (S_ISREG(st.st_mode)) {
            unsigned char h[8];
            FILE *f = fopen(p, "rb");
            if (!f) { fail(p); continue; }
            size_t n = fread(h, 1, sizeof h, f);
            fclose(f);
            fprintf(csv, "FILE,\"%s\",%lld,", p, (long long)st.st_size);
            for (size_t i = 0; i < n; i++) fprintf(csv, "%02x", h[i]);
            fputc('\n', csv);
            files++;
            bytes += st.st_size;
        }
    }
    closedir(d);
}

/* does the game executable mention a mods folder? */
static void probe(void) {
    char path[P], ctx[81];
    if (join(path, target, "eboot.bin")) return;
    FILE *f = fopen(path, "rb"), *o = fopen(LOGS "/eboot_mods.txt", "w");
    if (f && o) {
        unsigned w = 0;
        long pos = 0;
        int c, hits = 0;
        while (hits < 200 && (c = getc(f)) != EOF) {
            w = (w << 8) | (unsigned char)tolower(c);
            pos++;
            if (w != 0x6d6f6473) continue; /* "mods" */
            long back = pos < 44 ? pos : 44;
            fseek(f, pos - back, SEEK_SET);
            size_t n = fread(ctx, 1, 80, f);
            for (size_t i = 0; i < n; i++)
                if (!isprint((unsigned char)ctx[i])) ctx[i] = '.';
            ctx[n] = 0;
            fprintf(o, "0x%lx %s\n", pos - 4, ctx);
            fseek(f, pos, SEEK_SET);
            hits++;
        }
        fprintf(o, "hits=%d\n", hits);
    } else if (o) fputs("could not open eboot.bin\n", o);
    if (f) fclose(f);
    if (o) fclose(o);
}

static int report(void) {
    mkdir(LOGS, 0777);
    csv = fopen(LOGS "/files.csv", "w");
    if (!csv) { perror(LOGS); return -1; }
    fputs("type,path,size,first_bytes_or_error\n", csv);
    scan(target);
    scan(ROOT);
    fclose(csv);
    FILE *s = fopen(LOGS "/summary.txt", "w");
    if (!s) return -1;
    fprintf(s, "target=%s\nfiles=%ld\nbytes=%llu\nscan_errors=%ld\ndone=%d\nfailed=%d\n",
            target, files, bytes, errors, done, failed);
    return fclose(s);
}

/* list every path under dir related to 2K27 (read-only, symlinks not followed) */
static int hunt(const char *dir, FILE *o, int depth) {
    DIR *d = depth < 12 ? opendir(dir) : NULL;
    if (!d) return 0;
    struct dirent *e;
    int hits = 0;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[P], low[P];
        struct stat st;
        if (snprintf(p, P, "%s/%s", dir, e->d_name) >= P || lstat(p, &st)) continue;
        size_t i = 0;
        for (; e->d_name[i] && i < P - 1; i++) low[i] = tolower((unsigned char)e->d_name[i]);
        low[i] = 0;
        int isdir = S_ISDIR(st.st_mode);
        if (strstr(low, "2k27") || strstr(low, "ppsa35889") || (isdir && !strcmp(low, "mods"))) {
            fprintf(o, "%s %s\n", isdir ? "DIR " : "FILE", p);
            hits++;
        }
        if (isdir) hits += hunt(p, o, depth + 1);
    }
    closedir(d);
    return hits;
}

static void search(void) {
    static const char *roots[] = { HUNT };
    mkdir(LOGS, 0777);
    FILE *o = fopen(LOGS "/found.txt", "w");
    if (!o) return;
    int hits = 0;
    for (size_t i = 0; i < sizeof roots / sizeof *roots; i++) hits += hunt(roots[i], o, 0);
    fprintf(o, "hits=%d\n", hits);
    fclose(o);
    printf("search hits=%d, see " LOGS "/found.txt\n", hits);
}

/* on-screen popup on the PS5; does nothing extra on a PC */
static void notify(const char *msg) {
    puts(msg);
#ifdef __PROSPERO__
    int sceKernelSendNotificationRequest(int, void *, size_t, int);
    static struct { char pad[45]; char message[3075]; } req;
    snprintf(req.message, sizeof req.message, "%s", msg);
    sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
#endif
}

int main(void) {
    notify("2K27 loader started");
    mkdir(ROOT, 0777);
    FILE *f = fopen(ROOT "/target.txt", "r");
    if (f) {
        if (fgets(target, P, f)) target[strcspn(target, "\r\n")] = 0;
        fclose(f);
    }
    struct stat st;
    if (!*target || stat(target, &st) || !S_ISDIR(st.st_mode)) {
        search();
        notify("2K27: set " ROOT "/target.txt. Check " LOGS "/found.txt");
        return 1;
    }
    if (!access(ROOT "/restore", F_OK)) {
        walk(ROOT "/backup", "", restore);
        if (!failed) { unlink(ROOT "/restore"); unlink(ROOT "/apply"); }
    } else if (!access(ROOT "/apply", F_OK)) {
        walk(ROOT "/files", "", apply);
        if (!failed) unlink(ROOT "/apply");
    }
    char mods[P];
    if (join(mods, target, "mods") || stat(mods, &st) || !S_ISDIR(st.st_mode)) search();
    probe();
    int bad = report();
    char msg[128];
    snprintf(msg, sizeof msg, "2K27 finished: done=%d failed=%d log_error=%d", done, failed, bad != 0);
    notify(msg);
    return bad || failed;
}
