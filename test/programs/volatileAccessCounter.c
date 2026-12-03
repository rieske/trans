#define _GNU_SOURCE
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>
#include <ucontext.h>

// Counts the instructions that read and write each object the program lists in watched:
// a faulting access to a protected page is counted, then single-stepped with the page open.

#define PAGE 4096

struct Watched {
    volatile void *address;
    unsigned long size;
    const char *name;
};
extern const struct Watched watched[];
extern const int watchedCount;

static struct __attribute__((aligned(PAGE))) {
    int count;
    struct Watched objects[32];
    unsigned long reads[32];
    unsigned long writes[32];
} state;

static uintptr_t pageOf(uintptr_t address) {
    return address & ~(uintptr_t)(PAGE - 1);
}

static void protect(int access) {
    for (int i = 0; i < state.count; i++) {
        uintptr_t begin = (uintptr_t)state.objects[i].address;
        mprotect((void *)pageOf(begin), begin + state.objects[i].size - pageOf(begin), access);
    }
}

static int isWatchedPage(uintptr_t address) {
    for (int i = 0; i < state.count; i++) {
        uintptr_t begin = (uintptr_t)state.objects[i].address;
        if (pageOf(address) >= pageOf(begin) && pageOf(address) <= pageOf(begin + state.objects[i].size - 1)) {
            return 1;
        }
    }
    return 0;
}

static void onFault(int number, siginfo_t *info, void *context) {
    ucontext_t *uc = context;
    uintptr_t address = (uintptr_t)info->si_addr;
    if (!isWatchedPage(address)) {
        signal(SIGSEGV, SIG_DFL);
        return;
    }
    for (int i = 0; i < state.count; i++) {
        uintptr_t begin = (uintptr_t)state.objects[i].address;
        if (address >= begin && address < begin + state.objects[i].size) {
            if (uc->uc_mcontext.gregs[REG_ERR] & 2) {
                state.writes[i]++;
            } else {
                state.reads[i]++;
            }
        }
    }
    protect(PROT_READ | PROT_WRITE);
    uc->uc_mcontext.gregs[REG_EFL] |= 0x100;
}

static void onStep(int number, siginfo_t *info, void *context) {
    ((ucontext_t *)context)->uc_mcontext.gregs[REG_EFL] &= ~0x100;
    protect(PROT_NONE);
}

__attribute__((constructor)) static void start(void) {
    state.count = watchedCount;
    for (int i = 0; i < watchedCount; i++) {
        state.objects[i] = watched[i];
    }
    struct sigaction action = { 0 };
    action.sa_flags = SA_SIGINFO;
    action.sa_sigaction = onFault;
    sigaction(SIGSEGV, &action, 0);
    action.sa_sigaction = onStep;
    sigaction(SIGTRAP, &action, 0);
    protect(PROT_NONE);
}

__attribute__((destructor)) static void finish(void) {
    protect(PROT_READ | PROT_WRITE);
    for (int i = 0; i < state.count; i++) {
        printf("%s r%lu w%lu\n", state.objects[i].name, state.reads[i], state.writes[i]);
    }
}
