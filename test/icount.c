/*----------------------------------------------------------------------

                     This file is part of ElectribeOS

  ElectribeOS is free software: you can redistribute it and/or modify it
 under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

----------------------------------------------------------------------*/

/**
 * @file    icount.c
 *
 * @brief   Count the instructions a program executes between two markers.
 *
 * There are no performance counters to borrow on a shared machine and no
 * valgrind to install, so this single steps the program with ptrace and
 * counts program counters. It is slow, tens of thousands of instructions a
 * second, but exact: one 128 frame block of the sound engine is a few
 * hundred thousand to a few million instructions, which is tens of seconds.
 *
 * The program under test raises SIGSTOP either side of the code of interest.
 * Setup runs free, only the marked region is stepped.
 *
 *   ./icount ./bench_pcs > pcs.txt
 *   python3 icount_report.py bench_pcs pcs.txt
 */

/*----- Includes -----------------------------------------------------*/

#define _GNU_SOURCE

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/ptrace.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

/*----- Macros -------------------------------------------------------*/

#define MAX_MAPPINGS 64

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    uintptr_t start;
    uintptr_t end;
    uint32_t *counts; ///< One counter per byte of the mapping.
} t_mapping;

/*----- Static function prototypes -----------------------------------*/

static int find_code(pid_t pid, t_mapping *out, int max);
static void free_code(t_mapping *code, int count);
static int run(pid_t pid, t_mapping *code, int count);

/*----- Extern function implementations ------------------------------*/

int main(int argc, char **argv) {

    pid_t pid;
    int status;
    t_mapping code[MAX_MAPPINGS];
    int mapped;
    int result;

    if (argc < 2) {
        printf("usage: icount program [args...]\n");
        return 2;
    }

    pid = fork();

    if (pid == 0) {

        ptrace(PTRACE_TRACEME, 0, 0, 0);
        execv(argv[1], &argv[1]);
        fprintf(stderr, "icount: cannot run %s: %s\n", argv[1],
                strerror(errno));
        _exit(127);
    }

    if (pid < 0) {
        printf("icount: fork failed\n");
        return 1;
    }

    waitpid(pid, &status, 0);

    if (!WIFSTOPPED(status)) {
        printf("icount: the program did not stop at exec\n");
        return 1;
    }

    /* Run free until the first marker: setup must not be counted. */
    for (;;) {

        ptrace(PTRACE_CONT, pid, 0, 0);
        waitpid(pid, &status, 0);

        if (WIFEXITED(status) || WIFSIGNALED(status)) {
            printf("icount: the program finished without a marker\n");
            return 1;
        }

        if ((WIFSTOPPED(status)) && (WSTOPSIG(status) == SIGSTOP)) {
            break;
        }
    }

    mapped = find_code(pid, code, MAX_MAPPINGS);

    if (mapped <= 0) {
        printf("icount: cannot find the code segment\n");
        return 1;
    }

    result = run(pid, code, mapped);
    free_code(code, mapped);

    return result;
}

/*----- Static function implementations ------------------------------*/

/**
 * The executable mappings of the process, with a counter for every byte,
 * from /proc/pid/maps. Counting a sampled region needs the counters to be
 * somewhere, and a byte per byte of code is small.
 */
static int find_code(pid_t pid, t_mapping *out, int max) {

    char path[64];
    char line[512];
    FILE *file;
    int count = 0;

    snprintf(path, sizeof(path), "/proc/%d/maps", (int)pid);
    file = fopen(path, "r");

    if (file == 0) {
        return 0;
    }

    while ((fgets(line, sizeof(line), file) != 0) && (count < max)) {

        unsigned long start;
        unsigned long end;
        char perms[8];
        char *slash;

        if (sscanf(line, "%lx-%lx %7s", &start, &end, perms) != 3) {
            continue;
        }

        if (perms[2] != 'x') {
            continue;
        }

        /* Only the program itself: library code is not what we are counting
         * and its addresses move with the loader. */
        slash = strchr(line, '/');

        if (slash == 0) {
            continue;
        }

        out[count].start = (uintptr_t)start;
        out[count].end = (uintptr_t)end;
        /* One counter per byte of code: an instruction address is not
         * aligned, and rounding it to a word attributes the instruction to
         * the wrong address in the disassembly. */
        out[count].counts =
            calloc((size_t)(end - start) + 1u, sizeof(uint32_t));

        if (out[count].counts == 0) {
            free_code(out, count);
            fclose(file);
            return 0;
        }

        count++;
    }

    fclose(file);

    return count;
}

static void free_code(t_mapping *code, int count) {

    int i;

    for (i = 0; i < count; i++) {
        free(code[i].counts);
        code[i].counts = 0;
    }
}

/**
 * Single step from the first marker to the second, counting the program
 * counter it lands on, then write every address it visited and how often.
 */
static int run(pid_t pid, t_mapping *code, int count) {

    struct user_regs_struct regs;
    unsigned long long steps = 0;
    unsigned long long distinct = 0;
    uintptr_t lowest = (uintptr_t)-1;
    uintptr_t highest = 0;
    int index;
    int i;

    for (i = 0; i < count; i++) {

        if (code[i].start < lowest) {
            lowest = code[i].start;
        }

        if (code[i].end > highest) {
            highest = code[i].end;
        }
    }

    for (;;) {

        ptrace(PTRACE_SINGLESTEP, pid, 0, 0);
        waitpid(pid, 0, 0);

        if (ptrace(PTRACE_GETREGS, pid, 0, &regs) != 0) {
            break;
        }

        /* The second marker arrives as a stop the register read still
         * reports, so the region is what lies between the two. */
        if ((regs.rip < lowest) || (regs.rip >= highest)) {
            break;
        }

        for (index = 0; index < count; index++) {

            if ((regs.rip >= code[index].start) && (regs.rip < code[index].end)) {

                code[index].counts[regs.rip - code[index].start]++;
                steps++;
                break;
            }
        }
    }

    printf("total %llu\n", steps);

    for (index = 0; index < count; index++) {

        uintptr_t offset;

        for (offset = 0; offset < (code[index].end - code[index].start);
             offset++) {

            uint32_t hits = code[index].counts[offset];

            if (hits != 0) {
                printf("pc %lx %u\n", (unsigned long)(code[index].start + offset),
                       hits);
                distinct++;
            }
        }
    }

    printf("distinct %llu\n", distinct);

    return 0;
}

/*----- End of file --------------------------------------------------*/
