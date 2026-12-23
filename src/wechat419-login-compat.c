#define _GNU_SOURCE
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <libproc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <ctype.h>

#define TARGET_PATH "/Applications/WeChat-4.1.9-wechat-use.app/Contents/MacOS/WeChat"
#define VERSION_ORIGINAL 0xF264193Au
#define VERSION_COMPAT   0xF2642036u
#define NEEDLE "UnifiedPCMac"
#define FIELD_DELTA 0x28u
#define MAX_CANDIDATES 16

typedef struct { uint64_t start, end; } Region;
typedef struct { uint64_t field; uint32_t value; } Candidate;
static Candidate g_cands[MAX_CANDIDATES];
static int g_ncands = 0;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
typedef struct {
    mach_port_t task;
    Region *regions;
    size_t nregions;
    size_t nthreads;
    size_t tid;
    Candidate *cands;
    int ncands;
    pthread_mutex_t *mu;
    const char *needle;
} Worker;

static int check_target(pid_t pid) {
    char path[PROC_PIDPATHINFO_MAXSIZE];
    int len = proc_pidpath(pid, path, sizeof(path));
    if (len <= 0) { fprintf(stderr, "proc_pidpath failed\n"); return 0; }
    return strcmp(path, TARGET_PATH) == 0;
}

static void add_candidate(Worker *w, uint64_t field, uint32_t value) {
    (void)w;
    pthread_mutex_lock(&g_mu);
    if (g_ncands < MAX_CANDIDATES) {
        g_cands[g_ncands].field = field;
        g_cands[g_ncands].value = value;
        g_ncands++;
    }
    pthread_mutex_unlock(&g_mu);
}

static void scan_region(Worker *w, Region r) {
    size_t len = (size_t)(r.end - r.start);
    if (len < 4) return;
    const size_t chunk = 4 * 1024 * 1024;
    unsigned char *buf = malloc(chunk);
    if (!buf) return;
    size_t nlen = strlen(w->needle);
    size_t off = 0;
    while (off < len) {
        size_t n = len - off < chunk ? len - off : chunk;
        mach_vm_size_t out = 0;
        if (mach_vm_read_overwrite(w->task, r.start + off, n,
                (mach_vm_address_t)buf, &out) == KERN_SUCCESS && out == n) {
            unsigned char *p = buf, *lim = buf + n;
            while (p + nlen <= lim) {
                unsigned char *hit = memmem(p, (size_t)(lim - p), w->needle, nlen);
                if (!hit) break;
                uint64_t saddr = r.start + off + (uint64_t)(hit - buf);
                uint32_t v = 0;
                mach_vm_size_t vo = 0;
                if (saddr >= FIELD_DELTA &&
                    mach_vm_read_overwrite(w->task, saddr - FIELD_DELTA, 4,
                        (mach_vm_address_t)&v, &vo) == KERN_SUCCESS && vo == 4 &&
                    (v == VERSION_ORIGINAL || v == VERSION_COMPAT)) {
                    add_candidate(w, saddr - FIELD_DELTA, v);
                }
                p = hit + 1;
            }
        }
        off += n > nlen ? n - nlen : n;
        if (n == len - off && off == len) break;
    }
    free(buf);
}

static void *worker_main(void *arg) {
    Worker *w = arg;
    for (size_t i = w->tid; i < w->nregions; i += w->nthreads) {
        scan_region(w, w->regions[i]);
        if (g_ncands >= MAX_CANDIDATES) break;
    }
    return NULL;
}

static int parse_regions(pid_t pid, Region **out, size_t *count) {
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "/usr/bin/vmmap %d", pid);
    FILE *fp = popen(cmd, "r");
    if (!fp) { perror("popen vmmap"); return 0; }
    Region *regs = NULL;
    size_t n = 0, cap = 0;
    char line[4096];
    while (fgets(line, sizeof(line), fp)) {
        char *lp = line;
        while (*lp == ' ' || *lp == '\t') lp++;
        if (strncmp(lp, "Malloc", 6) != 0) continue;
        if (strstr(lp, "(empty)") || strstr(lp, "Guard") || strstr(lp, "Metadata")) continue;
        char *dash = strchr(lp, '-');
        if (!dash) continue;
        char *sp = dash;
        while (sp > lp && isxdigit((unsigned char)sp[-1])) sp--;
        if (sp == dash) continue;
        unsigned long long start = strtoull(sp, NULL, 16);
        unsigned long long end = strtoull(dash + 1, NULL, 16);
        if (end <= start) continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 64;
            Region *nr = realloc(regs, cap * sizeof(*regs));
            if (!nr) { free(regs); pclose(fp); return 0; }
            regs = nr;
        }
        regs[n].start = (uint64_t)start;
        regs[n].end = (uint64_t)end;
        n++;
    }
    pclose(fp);
    *out = regs; *count = n;
    return 1;
}

int main(int argc, char **argv) {
    int check = 0;
    const char *pidarg = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check") == 0) check = 1;
        else if (strcmp(argv[i], "--apply") == 0) check = 0;
        else pidarg = argv[i];
    }
    if (!pidarg) { fprintf(stderr, "usage: %s [--check|--apply] PID\n", argv[0]); return 2; }
    pid_t pid = atoi(pidarg);
    if (pid <= 0 || !check_target(pid)) { fprintf(stderr, "not managed WeChat\n"); return 3; }

    mach_port_t task = MACH_PORT_NULL;
    kern_return_t kr = task_for_pid(mach_task_self(), pid, &task);
    if (kr != KERN_SUCCESS) { fprintf(stderr, "task_for_pid failed (%d)\n", kr); return 1; }

    Region *regions = NULL; size_t nregions = 0;
    if (!parse_regions(pid, &regions, &nregions) || nregions == 0) {
        fprintf(stderr, "no Malloc Small regions\n");
        mach_port_deallocate(mach_task_self(), task);
        return 1;
    }

    size_t nthreads = 8;
    pthread_t threads[8];
    Worker ws[8];
    for (size_t i = 0; i < nthreads; i++) {
        ws[i].task = task; ws[i].regions = regions; ws[i].nregions = nregions;
        ws[i].nthreads = nthreads; ws[i].tid = i; ws[i].needle = NEEDLE;
    }
    for (size_t i = 0; i < nthreads; i++)
        pthread_create(&threads[i], NULL, worker_main, &ws[i]);
    for (size_t i = 0; i < nthreads; i++) pthread_join(threads[i], NULL);
    free(regions);
    if (g_ncands == 0) {
        fprintf(stderr, "version field not found\n");
        mach_port_deallocate(mach_task_self(), task);
        return 1;
    }
    if (g_ncands > 1) {
        fprintf(stderr, "ambiguous version fields (%d)\n", g_ncands);
        mach_port_deallocate(mach_task_self(), task);
        return 2;
    }
    Candidate c = g_cands[0];
    if (c.value == VERSION_COMPAT) {
        printf("compatible\n");
        mach_port_deallocate(mach_task_self(), task);
        return 0;
    }
    if (check) {
        printf("original 0x%llx\n", (unsigned long long)c.field);
        mach_port_deallocate(mach_task_self(), task);
        return 0;
    }
    uint32_t replacement = VERSION_COMPAT;
    kern_return_t wr = mach_vm_write(task, c.field, (vm_offset_t)&replacement, 4);
    if (wr != KERN_SUCCESS) {
        fprintf(stderr, "mach_vm_write failed (%d)\n", wr);
        mach_port_deallocate(mach_task_self(), task);
        return 1;
    }
    uint32_t verify = 0; mach_vm_size_t vo = 0;
    if (mach_vm_read_overwrite(task, c.field, 4, (mach_vm_address_t)&verify, &vo) != KERN_SUCCESS ||
        vo != 4 || verify != VERSION_COMPAT) {
        fprintf(stderr, "write verify failed\n");
        mach_port_deallocate(mach_task_self(), task);
        return 1;
    }
    printf("patched\n");
    mach_port_deallocate(mach_task_self(), task);
    return 0;
}
