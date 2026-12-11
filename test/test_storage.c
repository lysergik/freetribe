/*----------------------------------------------------------------------

                     This file is part of ElectribeOS

                    A clean-room Electribe 2 firmware.

  ElectribeOS is free software: you can redistribute it and/or modify it
 under the terms of the GNU Affero General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
                  (at your option) any later version.

        ElectribeOS is distributed in the hope that it will be useful,
       but WITHOUT ANY WARRANTY; without even the implied warranty of
        MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
          See the GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
 along with this program. If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    test_storage.c
 *
 * @brief   Storage and patch sync checks, including the RAM card backend
 *          that models FatFS errors.
 *
 * Moved out of test_eos.c unchanged when the suite was split by concern.
 */

#include "test_host.h"


/*----- Storage and patch sync ----------------------------------------*/


static uint32_t g_sync_calls;
static uint16_t g_sync_index;
static uint16_t g_sync_value;
static uint16_t g_probe_index;
static uint16_t g_probe_value;

static void _sync_sink(void *ctx, uint16_t index, uint16_t value) {

    g_sync_calls++;
    g_sync_index = index;
    g_sync_value = value;

    if (ctx != 0) {
        *(uint32_t *)ctx += 1;
    }
}

static void _probe_sink(void *ctx, uint16_t index, uint16_t value) {

    (void)ctx;

    if (index == g_probe_index) {
        g_probe_value = value;
    }
}

static void test_sync(void) {

    static t_eos_pattern pattern;
    t_eos_sync sync;
    uint32_t ctx_calls = 0;

    eos_patch_defaults(&pattern);
    check(pattern.master[EOS_M_TEMPO_SYNC] == 0,
          "new patterns start free of tempo sync", __LINE__);
    eos_sync_init(&sync, _sync_sink, &ctx_calls);

    pattern.part[2].p[EOS_P_CUTOFF] = 512;
    g_sync_calls = 0;

    check(eos_sync_part(&sync, &pattern, 2) == EOS_PART_PARAM_COUNT,
          "sync sends every part param", __LINE__);
    check(g_sync_calls == EOS_PART_PARAM_COUNT, "sink saw every param", __LINE__);
    check(g_sync_index == ((2u << 8) | (EOS_PART_PARAM_COUNT - 1)),
          "sync packs the part index", __LINE__);
    check(ctx_calls == EOS_PART_PARAM_COUNT, "sink context passed", __LINE__);

    /* A single parameter reaches the right slot with the right value. */
    g_sync_calls = 0;
    eos_sync_part(&sync, &pattern, 1);
    check(g_sync_calls == EOS_PART_PARAM_COUNT, "part 1 synced", __LINE__);

    g_sync_calls = 0;
    check(eos_sync_all(&sync, &pattern) ==
              (uint32_t)EOS_PART_COUNT * EOS_PART_PARAM_COUNT,
          "sync all parts", __LINE__);
    check(g_sync_calls == (uint32_t)EOS_PART_COUNT * EOS_PART_PARAM_COUNT,
          "sink saw all parts", __LINE__);

    /* Master parameters map onto the master effect slots. */
    pattern.master[EOS_M_FX_TYPE] = EOS_FX_DELAY;
    pattern.master[EOS_M_FX_MIX] = 600;
    g_sync_calls = 0;

    check(eos_sync_master(&sync, &pattern) == 6, "six master params", __LINE__);
    check(g_sync_index == EOS_DSP_MFX_SYNC_PARAM, "last master slot", __LINE__);

    g_sync_calls = 0;
    eos_sync_master(&sync, &pattern);
    (void)g_sync_calls;

    /* Values above the engine range are clamped, not wrapped. */
    pattern.part[0].p[EOS_P_AMP_LEVEL] = 5000;
    {
        t_eos_sync probe;

        g_probe_index = EOS_P_AMP_LEVEL;
        g_probe_value = 0;
        eos_sync_init(&probe, _probe_sink, 0);
        eos_sync_part(&probe, &pattern, 0);
        check(g_probe_value == EOS_PARAM_MAX, "clamped value", __LINE__);
    }

    /* A missing sink must not crash or claim work. */
    eos_sync_init(&sync, 0, 0);
    check(eos_sync_part(&sync, &pattern, 0) == 0, "no sink no work", __LINE__);
    check(eos_sync_all(&sync, &pattern) == 0, "no sink no work all", __LINE__);
    check(eos_sync_master(&sync, &pattern) == 0, "no sink no master", __LINE__);
}

#define TEST_RAM_PATTERN_SLOTS 250
#define TEST_RAM_STAGING TEST_RAM_PATTERN_SLOTS
#define TEST_RAM_BACKUP_BASE (TEST_RAM_STAGING + 1)
#define TEST_RAM_SLOTS (TEST_RAM_BACKUP_BASE + TEST_RAM_PATTERN_SLOTS)
#define TEST_RAM_SIZE (32 * 1024)

/* One backup per slot, as the card would have. The index needs to hold
 * more than 255, which is why it is not a uint8_t. */
static uint16_t _ram_bak_slot(uint8_t slot) {

    return (uint16_t)(TEST_RAM_BACKUP_BASE + slot);
}

struct t_eos_file {
    uint16_t slot;
};

typedef struct {
    uint32_t length;
    uint32_t pos;
    bool used;
    uint8_t data[TEST_RAM_SIZE];
} t_ram_slot;

static t_ram_slot g_ram[TEST_RAM_SLOTS];

/* What the card would say if it were nearly full, or failing. */
static uint64_t g_ram_free = 8u * 1024u * 1024u;
static int g_ram_write_budget = -1;
static bool g_ram_rename_fails;
static bool g_ram_remove_fails;
static bool g_ram_remove_missing_fails;
static int g_ram_lock_depth;
static bool g_ram_remove_saw_lock;

/* Which pattern a temporary in the staging slot belongs to, for the listing. */
static int g_ram_tmp_for = -1;

/* "/EOS/PAT_007.eospat", "...tmp" or "...bak": temporaries and backups
 * get their own slots so a listing can report them. */
static uint16_t _ram_slot_of(const char *path) {

    const char *name = strrchr(path, '/');
    uint16_t slot;

    name = (name != NULL) ? (name + 1) : path;

    slot = (uint16_t)(((name[4] - '0') * 100) + ((name[5] - '0') * 10) +
                      (name[6] - '0'));

    if (strstr(name, ".tmp") != NULL) {
        return TEST_RAM_STAGING;
    }

    if (strstr(name, ".bak") != NULL) {
        return _ram_bak_slot(slot);
    }

    return slot;
}

static t_eos_file *_ram_open(void *ctx, const char *path, bool write) {

    static struct t_eos_file file;
    uint16_t slot = _ram_slot_of(path);

    (void)ctx;

    if (write) {
        g_ram[slot].length = 0;
        g_ram[slot].used = true;
    } else if (!g_ram[slot].used) {
        return NULL;
    }

    if ((slot == TEST_RAM_STAGING) && (strstr(path, ".tmp") != NULL)) {
        g_ram_tmp_for = (int)(((path[9] - '0') * 100) + ((path[10] - '0') * 10) +
                              (path[11] - '0'));
    }

    g_ram[slot].pos = 0;
    file.slot = slot;

    return &file;
}

static int _ram_read(t_eos_file *file, uint8_t *data, uint32_t length) {

    t_ram_slot *slot = &g_ram[file->slot];

    if ((slot->pos + length) > slot->length) {
        return -1;
    }

    memcpy(data, &slot->data[slot->pos], length);
    slot->pos += length;

    return 0;
}

static int _ram_write(t_eos_file *file, const uint8_t *data, uint32_t length) {

    t_ram_slot *slot = &g_ram[file->slot];

    if ((slot->pos + length) > TEST_RAM_SIZE) {
        return -1;
    }

    if ((g_ram_write_budget >= 0) && (length > (uint32_t)g_ram_write_budget)) {
        return -1;
    }

    if (g_ram_write_budget >= 0) {
        g_ram_write_budget -= (int)length;
    }

    memcpy(&slot->data[slot->pos], data, length);
    slot->pos += length;

    if (slot->pos > slot->length) {
        slot->length = slot->pos;
    }

    return 0;
}

static int _ram_close(t_eos_file *file) {

    (void)file;

    return 0;
}

static bool _ram_exists(void *ctx, const char *path) {

    (void)ctx;

    return g_ram[_ram_slot_of(path)].used;
}

static int _ram_remove(void *ctx, const char *path) {

    uint16_t slot = _ram_slot_of(path);

    (void)ctx;

    if (g_ram_lock_depth > 0) {
        g_ram_remove_saw_lock = true;
    }

    if (g_ram_remove_fails) {
        return -1;
    }

    /* FatFS returns FR_NO_FILE for a missing file. A backend that does the
     * same must not make erase fail when only the backup is left. */
    if (g_ram_remove_missing_fails && !g_ram[slot].used) {
        return -1;
    }

    g_ram[slot].used = false;
    g_ram[slot].length = 0;

    if (slot == TEST_RAM_STAGING) {
        g_ram_tmp_for = -1;
    }

    return 0;
}

static int _ram_rename(void *ctx, const char *from, const char *to) {

    uint16_t src = _ram_slot_of(from);
    uint16_t dst = _ram_slot_of(to);

    (void)ctx;

    if (g_ram_rename_fails || !g_ram[src].used) {
        return -1;
    }

    /* f_rename returns FR_EXIST rather than replacing: the storage layer
     * moves the old file aside first, and this backend has to be as strict
     * as the card or the tests would prove nothing. */
    if (g_ram[dst].used && (src != dst)) {
        return -1;
    }

    memcpy(&g_ram[dst], &g_ram[src], sizeof(g_ram[0]));
    g_ram[dst].pos = 0;
    g_ram[src].used = false;
    g_ram[src].length = 0;

    return 0;
}

static int _ram_free_space(void *ctx, uint64_t *bytes) {

    (void)ctx;

    *bytes = g_ram_free;

    return 0;
}

static void _ram_lock(void *ctx) {

    (void)ctx;

    g_ram_lock_depth++;
}

static void _ram_unlock(void *ctx) {

    (void)ctx;

    if (g_ram_lock_depth > 0) {
        g_ram_lock_depth--;
    }
}

static int _ram_list(void *ctx, void (*visit)(void *user, const char *name),
                     void *user) {

    char name[32];
    int slot;

    (void)ctx;

    for (slot = 0; slot < TEST_RAM_PATTERN_SLOTS; slot++) {

        if (!g_ram[slot].used) {
            continue;
        }

        snprintf(name, sizeof(name), "PAT_%03d.eospat", slot);
        visit(user, name);
    }

    for (slot = 0; slot < TEST_RAM_PATTERN_SLOTS; slot++) {

        if (!g_ram[_ram_bak_slot((uint8_t)slot)].used) {
            continue;
        }

        snprintf(name, sizeof(name), "PAT_%03d.bak", slot);
        visit(user, name);
    }

    if (g_ram[TEST_RAM_STAGING].used && (g_ram_tmp_for >= 0)) {

        snprintf(name, sizeof(name), "PAT_%03d.tmp", g_ram_tmp_for);
        visit(user, name);
    }

    return 0;
}

static void test_storage_mount_status(void) {

    check(eos_storage_mount_status(false, 0) == EOS_STORAGE_MOUNT_NO_CARD,
          "no card wins over a good result", __LINE__);
    check(eos_storage_mount_status(
              false, EOS_STORAGE_MOUNT_RESULT_NO_FILESYSTEM) ==
              EOS_STORAGE_MOUNT_NO_CARD,
          "no card wins over no filesystem", __LINE__);
    check(eos_storage_mount_status(true, 0) == EOS_STORAGE_MOUNT_OK,
          "a good mount is ready", __LINE__);
    check(eos_storage_mount_status(
              true, EOS_STORAGE_MOUNT_RESULT_NO_FILESYSTEM) ==
              EOS_STORAGE_MOUNT_NOT_FAT,
          "no filesystem means not FAT", __LINE__);
    check(eos_storage_mount_status(true, -5) == EOS_STORAGE_MOUNT_FAILED,
          "another mount error is a card error", __LINE__);
}

static void test_storage(void) {

    static t_eos_pattern saved;
    static t_eos_pattern loaded;
    static const t_eos_storage storage = {
        "ram",
        _ram_open,
        _ram_read,
        _ram_write,
        _ram_close,
        _ram_exists,
        _ram_remove,
        _ram_rename,
        _ram_free_space,
        _ram_list,
        _ram_lock,
        _ram_unlock,
    };
    /* The shape every backend had before rename existed: it still works,
     * it just cannot save atomically. */
    static const t_eos_storage plain = {
        "plain", _ram_open, _ram_read, _ram_write,
        _ram_close, _ram_exists, _ram_remove,
        NULL, NULL, NULL,
        NULL, NULL,
    };
    /* An atomic backend that cannot answer exists: erase must refuse it. */
    static const t_eos_storage rename_only = {
        "rename-only", _ram_open, _ram_read, _ram_write,
        _ram_close, NULL, _ram_remove,
        _ram_rename, NULL, NULL,
        NULL, NULL,
    };

    eos_patch_defaults(&saved);
    saved.bpm = 143;
    saved.part[3].p[EOS_P_CUTOFF] = 700;
    saved.pattern[3].length = 32;
    saved.pattern[3].steps[5].flags |= EOS_STEP_ACTIVE;

    check(eos_storage_is_atomic(&storage), "ram backend saves atomically",
          __LINE__);
    check(!eos_storage_is_atomic(&plain), "plain backend does not", __LINE__);

    check(eos_storage_save_pattern(&storage, 0, 7, &saved) == 0,
          "pattern saves", __LINE__);
    check(eos_storage_has_pattern(&storage, 0, 7), "pattern exists", __LINE__);
    check(!g_ram[TEST_RAM_STAGING].used, "temporary renamed away", __LINE__);

    memset(&loaded, 0, sizeof(loaded));
    check(eos_storage_load_pattern(&storage, 0, 7, &loaded) == 0,
          "pattern loads", __LINE__);
    check(loaded.bpm == 143, "bpm survives", __LINE__);
    check(loaded.part[3].p[EOS_P_CUTOFF] == 700, "param survives", __LINE__);
    check(loaded.pattern[3].length == 32, "length survives", __LINE__);
    check((loaded.pattern[3].steps[5].flags & EOS_STEP_ACTIVE) != 0,
          "step survives", __LINE__);

    /* A corrupt file must leave the live pattern alone, not reset it. */
    {
        static t_eos_pattern untouched;

        memcpy(&untouched, &loaded, sizeof(untouched));
        g_ram[7].data[20] ^= 0xff;
        check(eos_storage_load_pattern(&storage, 0, 7, &loaded) != 0,
              "corrupt load refused", __LINE__);
        check(memcmp(&loaded, &untouched, sizeof(loaded)) == 0,
              "corrupt load leaves pattern", __LINE__);
        g_ram[7].data[20] ^= 0xff;
    }

    /* A CRC-valid file with an out-of-range field is a bad file too: it
     * must not replace the live pattern. */
    {
        static t_eos_pattern bad;
        static t_eos_pattern before;

        eos_patch_defaults(&bad);
        bad.part[0].midi_ch = 16;
        check(eos_storage_save_pattern(&storage, 0, 8, &bad) == 0,
              "a file with a bad field saves", __LINE__);

        memcpy(&before, &loaded, sizeof(before));
        check(eos_storage_load_pattern(&storage, 0, 8, &loaded) ==
                  EOS_STORAGE_E_FORMAT,
              "a bad field is refused as a bad file", __LINE__);
        check(memcmp(&loaded, &before, sizeof(loaded)) == 0,
              "the live pattern survives a bad field", __LINE__);
        check(eos_storage_erase_pattern(&storage, 0, 8) == 0,
              "the bad field slot cleans up", __LINE__);
    }

    check(!eos_storage_has_pattern(&storage, 0, 6), "empty slot empty", __LINE__);
    check(eos_storage_load_pattern(&storage, 0, 6, &loaded) < 0,
          "missing slot refused", __LINE__);
    check(eos_storage_erase_pattern(&storage, 0, 7) == 0, "erase works", __LINE__);
    check(!eos_storage_has_pattern(&storage, 0, 7), "erased slot empty", __LINE__);

    /* A slot the pattern file naming does not reach is refused, not folded
     * onto another slot. */
    check(eos_storage_save_pattern(&storage, 0, 250, &saved) ==
              EOS_STORAGE_E_ARG,
          "slot 250 refused", __LINE__);
    check(eos_storage_load_pattern(&storage, 0, 250, &loaded) ==
              EOS_STORAGE_E_ARG,
          "slot 250 cannot load", __LINE__);
    check(!eos_storage_has_pattern(&storage, 0, 250), "slot 250 does not exist",
          __LINE__);
    check(eos_storage_erase_pattern(&storage, 0, 250) == EOS_STORAGE_E_ARG,
          "slot 250 cannot erase", __LINE__);

    /* A save that fails half way leaves the file that was already there. */
    check(eos_storage_save_pattern(&storage, 0, 9, &saved) == 0,
          "second slot saves", __LINE__);

    {
        t_eos_pattern newer;

        eos_patch_defaults(&newer);
        newer.bpm = 90;

        g_ram_write_budget = 64;
        check(eos_storage_save_pattern(&storage, 0, 9, &newer) ==
                  EOS_STORAGE_E_IO,
              "a short write fails the save", __LINE__);
        g_ram_write_budget = -1;

        check(!g_ram[TEST_RAM_STAGING].used, "failed save cleans up", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 9, &loaded) == 0,
              "the old pattern still loads", __LINE__);
        check(loaded.bpm == 143, "and it is the old one", __LINE__);
    }

    /* A rename that fails is a failed save, not a corrupt one. */
    {
        t_eos_pattern newer;

        eos_patch_defaults(&newer);
        newer.bpm = 80;

        g_ram_rename_fails = true;
        check(eos_storage_save_pattern(&storage, 0, 9, &newer) ==
                  EOS_STORAGE_E_IO,
              "a failed rename fails the save", __LINE__);
        g_ram_rename_fails = false;

        check(!g_ram[TEST_RAM_STAGING].used, "rename failure cleans up",
              __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 9, &loaded) == 0,
              "the old pattern still loads after rename failure", __LINE__);
        check(loaded.bpm == 143, "and it is still the old one", __LINE__);
    }

    /* Saving over a slot that already exists: f_rename refuses to replace,
     * so the save has to move the old file aside first. */
    {
        t_eos_pattern newer;

        check(eos_storage_save_pattern(&storage, 0, 13, &saved) == 0,
              "slot 13 saves", __LINE__);

        eos_patch_defaults(&newer);
        newer.bpm = 81;

        check(eos_storage_save_pattern(&storage, 0, 13, &newer) == 0,
              "a save replaces an existing pattern", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 13, &loaded) == 0,
              "the replaced pattern loads", __LINE__);
        check(loaded.bpm == 81, "the new pattern is on the card", __LINE__);
        check(!g_ram[_ram_bak_slot(13)].used, "the backup is removed", __LINE__);
        check(!g_ram[TEST_RAM_STAGING].used, "no temporary is left", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 13) == 0,
              "slot 13 cleans up", __LINE__);
    }

    /* Power cut between moving the old pattern aside and renaming the new
     * one in: only a backup is left, and recovery restores it. */
    {
        check(eos_storage_save_pattern(&storage, 0, 11, &saved) == 0,
              "slot 11 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_011.eospat", "/EOS/PAT_011.bak") == 0,
              "an interrupted save leaves a backup", __LINE__);
        check(!eos_storage_has_pattern(&storage, 0, 11),
              "the pattern is missing", __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery runs", __LINE__);
        check(eos_storage_has_pattern(&storage, 0, 11),
              "the backup is the pattern again", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 11, &loaded) == 0,
              "the recovered pattern loads", __LINE__);
        check(loaded.bpm == 143, "and it is the old one", __LINE__);
        check(!g_ram[_ram_bak_slot(11)].used, "the backup is consumed", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 11) == 0,
              "slot 11 cleans up", __LINE__);
    }

    /* A backup beside a live pattern is stale: the pattern won, the backup
     * goes. */
    {
        check(eos_storage_save_pattern(&storage, 0, 12, &saved) == 0,
              "slot 12 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_012.eospat", "/EOS/PAT_012.bak") == 0,
              "a stale backup is staged", __LINE__);
        check(eos_storage_save_pattern(&storage, 0, 12, &saved) == 0,
              "a leftover backup does not block the next save", __LINE__);
        check(g_ram[_ram_bak_slot(12)].used,
              "the only copy is kept while the new one is written", __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery runs again", __LINE__);
        check(eos_storage_has_pattern(&storage, 0, 12),
              "the live pattern survives", __LINE__);
        check(!g_ram[_ram_bak_slot(12)].used,
              "recovery clears the now stale backup", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 12) == 0,
              "slot 12 cleans up", __LINE__);
    }

    /* Erasing a slot takes its backup with it: otherwise recovery would
     * rename the backup back and the erased pattern would return. */
    {
        check(eos_storage_save_pattern(&storage, 0, 14, &saved) == 0,
              "slot 14 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_014.eospat", "/EOS/PAT_014.bak") == 0,
              "slot 14 gets a backup", __LINE__);

        g_ram_remove_missing_fails = true;
        g_ram_lock_depth = 0;
        g_ram_remove_saw_lock = false;
        check(eos_storage_erase_pattern(&storage, 0, 14) == 0,
              "erase succeeds on an empty slot with a backup", __LINE__);
        g_ram_remove_missing_fails = false;
        check(g_ram_remove_saw_lock, "erase holds the storage lock", __LINE__);
        check(g_ram_lock_depth == 0, "erase releases the storage lock",
              __LINE__);
        check(!g_ram[_ram_bak_slot(14)].used, "erase takes the backup",
              __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery after erase", __LINE__);
        check(!eos_storage_has_pattern(&storage, 0, 14),
              "the erased pattern does not come back", __LINE__);
    }

    /* If the backup cannot be removed, erase must fail before it touches the
     * live pattern; otherwise the backup would restore the erased pattern. */
    {
        check(eos_storage_save_pattern(&storage, 0, 18, &saved) == 0,
              "slot 18 saves", __LINE__);
        memcpy(&g_ram[_ram_bak_slot(18)], &g_ram[18], sizeof(g_ram[0]));
        g_ram[_ram_bak_slot(18)].pos = 0;

        g_ram_lock_depth = 0;
        g_ram_remove_saw_lock = false;
        g_ram_remove_fails = true;
        check(eos_storage_erase_pattern(&storage, 0, 18) ==
                  EOS_STORAGE_E_IO,
              "an unremovable backup fails the erase", __LINE__);
        g_ram_remove_fails = false;

        check(g_ram_remove_saw_lock,
              "a failed erase held the storage lock", __LINE__);
        check(g_ram_lock_depth == 0,
              "a failed erase releases the storage lock", __LINE__);
        check(eos_storage_has_pattern(&storage, 0, 18),
              "the live pattern survives that failure", __LINE__);
        check(g_ram[_ram_bak_slot(18)].used,
              "and the backup is still there", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 18) == 0,
              "slot 18 erases once the backup can go", __LINE__);
        check(!g_ram[_ram_bak_slot(18)].used, "slot 18 takes its backup",
              __LINE__);
    }

    /* A temporary left by an interrupted save is not a pattern, and
     * recovery removes it. */
    {
        t_eos_file *temp = _ram_open(0, "/EOS/PAT_015.tmp", true);

        check(temp != NULL, "a stray temporary can be written", __LINE__);
        (void)_ram_close(temp);
        check(g_ram[TEST_RAM_STAGING].used, "the temporary exists", __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery cleans temporaries", __LINE__);
        check(!g_ram[TEST_RAM_STAGING].used, "the temporary is gone", __LINE__);
        check(!eos_storage_has_pattern(&storage, 0, 15),
              "a temporary is not a pattern", __LINE__);
    }

    /* The backup is the only copy: a save that cannot complete must leave
     * it alone, and recovery must bring the pattern back. */
    {
        t_eos_pattern newer;

        check(eos_storage_save_pattern(&storage, 0, 16, &saved) == 0,
              "slot 16 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_016.eospat", "/EOS/PAT_016.bak") == 0,
              "slot 16 is a backup only", __LINE__);

        eos_patch_defaults(&newer);
        newer.bpm = 90;

        g_ram_rename_fails = true;
        check(eos_storage_save_pattern(&storage, 0, 16, &newer) ==
                  EOS_STORAGE_E_IO,
              "a failed save in that state fails", __LINE__);
        g_ram_rename_fails = false;

        check(g_ram[_ram_bak_slot(16)].used,
              "and it does not eat the only copy", __LINE__);

        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery after the failure", __LINE__);
        check(eos_storage_has_pattern(&storage, 0, 16),
              "the last copy becomes the pattern", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 16, &loaded) == 0,
              "the recovered pattern loads", __LINE__);
        check(loaded.bpm == 143, "and it is the old one", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 16) == 0,
              "slot 16 cleans up", __LINE__);
    }

    /* A stale backup that cannot be removed fails the save with the live
     * pattern intact, rather than racing the rename into FR_EXIST. */
    {
        check(eos_storage_save_pattern(&storage, 0, 17, &saved) == 0,
              "slot 17 saves", __LINE__);
        check(_ram_rename(0, "/EOS/PAT_017.eospat", "/EOS/PAT_017.bak") == 0,
              "slot 17 gets a backup", __LINE__);
        check(eos_storage_save_pattern(&storage, 0, 17, &saved) == 0,
              "slot 17 saves again", __LINE__);

        g_ram_remove_fails = true;
        check(eos_storage_save_pattern(&storage, 0, 17, &saved) ==
                  EOS_STORAGE_E_IO,
              "an unremovable stale backup fails the save", __LINE__);
        g_ram_remove_fails = false;

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_pattern(&storage, 0, 17, &loaded) == 0,
              "the live pattern survives that failure", __LINE__);

        check(eos_storage_save_pattern(&storage, 0, 17, &saved) == 0,
              "and saves once the backup can be removed", __LINE__);

        check(eos_storage_erase_pattern(&storage, 0, 17) == 0,
              "slot 17 cleans up", __LINE__);
    }

    /* More than eight interrupted saves are all repaired. */
    {
        char path[EOS_STORAGE_PATH_LEN];
        char backup[EOS_STORAGE_PATH_LEN];
        uint8_t slot;
        bool saved_all = true;
        bool staged_all = true;
        bool restored_all = true;
        bool erased_all = true;

        for (slot = 20; slot < 30; slot++) {
            saved_all = saved_all &&
                        (eos_storage_save_pattern(&storage, 0, slot, &saved) ==
                         0);
            eos_storage_path(path, sizeof(path), slot);
            eos_storage_backup_path(backup, sizeof(backup), slot);
            staged_all = staged_all && (_ram_rename(0, path, backup) == 0);
        }

        check(saved_all, "ten slots save before recovery", __LINE__);
        check(staged_all, "ten patterns become backups", __LINE__);
        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_OK,
              "recovery handles more than eight backups", __LINE__);

        for (slot = 20; slot < 30; slot++) {
            restored_all = restored_all &&
                           eos_storage_has_pattern(&storage, 0, slot) &&
                           !g_ram[_ram_bak_slot(slot)].used;
            erased_all = erased_all &&
                         (eos_storage_erase_pattern(&storage, 0, slot) == 0) &&
                         !eos_storage_has_pattern(&storage, 0, slot);
        }

        check(restored_all, "all ten backups were restored", __LINE__);
        check(erased_all, "all ten recovered slots erased", __LINE__);
    }

    /* A repair that fails is an I/O error, not silent success. */
    {
        char path[EOS_STORAGE_PATH_LEN];
        char backup[EOS_STORAGE_PATH_LEN];

        check(eos_storage_save_pattern(&storage, 0, 30, &saved) == 0,
              "slot 30 saves before the failed repair", __LINE__);
        eos_storage_path(path, sizeof(path), 30);
        eos_storage_backup_path(backup, sizeof(backup), 30);
        check(_ram_rename(0, path, backup) == 0,
              "slot 30 becomes a backup", __LINE__);

        g_ram_rename_fails = true;
        check(eos_storage_recover(&storage, 0) == EOS_STORAGE_E_IO,
              "a failed repair is an I/O error", __LINE__);
        g_ram_rename_fails = false;

        check(_ram_remove(0, backup) == 0, "slot 30 backup is removed",
              __LINE__);
        check(!g_ram[_ram_bak_slot(30)].used,
              "slot 30 is clean for the next test", __LINE__);
    }

    /* A card with no room is refused before anything is written. */
    {
        t_eos_pattern newer;

        eos_patch_defaults(&newer);
        newer.bpm = 70;

        g_ram_free = 1024;
        check(eos_storage_save_pattern(&storage, 0, 9, &newer) ==
                  EOS_STORAGE_E_NOSPACE,
              "a full card is refused", __LINE__);
        g_ram_free = 8u * 1024u * 1024u;

        check(!eos_storage_has_pattern(&storage, 0, 10),
              "a refused save writes nothing", __LINE__);
    }

    /* Space is readable when the backend offers it. */
    {
        uint64_t free_bytes = 0;

        check(eos_storage_free_space(&storage, 0, &free_bytes),
              "free space is readable", __LINE__);
        check(free_bytes == g_ram_free, "free space is the backend's", __LINE__);
        check(!eos_storage_free_space(&plain, 0, &free_bytes),
              "a backend without it says so", __LINE__);
    }

    /* The slot map says which files exist without opening 250 of them. */
    {
        uint8_t map[(TEST_RAM_PATTERN_SLOTS + 7) / 8];
        size_t i;
        unsigned bits = 0;

        check(eos_storage_save_pattern(&storage, 0, 0, &saved) == 0,
              "slot 0 saves", __LINE__);
        check(eos_storage_save_pattern(&storage, 0, 249, &saved) == 0,
              "slot 249 saves", __LINE__);

        memset(map, 0, sizeof(map));
        check(eos_storage_pattern_map(&storage, 0, map, sizeof(map)) == 0,
              "the map lists", __LINE__);

        check((map[0] & 1u) != 0, "slot 0 is set", __LINE__);
        check((map[9 >> 3] & (1u << (9 & 7))) != 0, "slot 9 is set",
              __LINE__);
        check((map[249 >> 3] & (1u << (249 & 7))) != 0, "slot 249 is set",
              __LINE__);
        check((map[1] & 1u) == 0, "a gap is not set", __LINE__);

        for (i = 0; i < sizeof(map); i++) {
            unsigned j;

            for (j = 0; j < 8; j++) {
                bits += (map[i] >> j) & 1u;
            }
        }

        check(bits == 3, "exactly three slots are marked", __LINE__);
        check(eos_storage_pattern_map(&storage, 0, map, 2) ==
                  EOS_STORAGE_E_ARG,
              "a short map is refused", __LINE__);
        check(eos_storage_pattern_map(&plain, 0, map, sizeof(map)) ==
                  EOS_STORAGE_E_ARG,
              "a backend that cannot list says so", __LINE__);
    }

    /* A backend without rename still saves and loads, without atomicity. */
    check(eos_storage_save_pattern(&plain, 0, 3, &saved) == 0,
          "plain backend saves", __LINE__);
    check(eos_storage_has_pattern(&plain, 0, 3), "plain backend exists",
          __LINE__);
    check(eos_storage_erase_pattern(&plain, 0, 3) == 0,
          "plain backend erases", __LINE__);
    check(!eos_storage_has_pattern(&plain, 0, 3),
          "plain backend erase removes the pattern", __LINE__);

    /* An atomic backend that cannot answer exists cannot remove a backup
     * safely, so erase refuses it rather than claiming success. */
    check(eos_storage_erase_pattern(&rename_only, 0, 3) ==
              EOS_STORAGE_E_ARG,
          "an atomic backend without exists refuses erase", __LINE__);

    /* Sample sources live beside the patterns. */
    {
        char path[EOS_STORAGE_PATH_LEN];

        eos_storage_sample_path(path, sizeof(path), 7);
        check(strcmp(path, "/EOS/SMP_007.wav") == 0, "sample path", __LINE__);

        eos_storage_sample_path(path, sizeof(path), 249);
        check(strcmp(path, "/EOS/SMP_249.wav") == 0, "sample path 249", __LINE__);

        eos_storage_path(path, sizeof(path), 42);
        check(strcmp(path, "/EOS/PAT_042.eospat") == 0, "pattern path", __LINE__);

        eos_storage_temp_path(path, sizeof(path), 42);
        check(strcmp(path, "/EOS/PAT_042.tmp") == 0, "temporary path", __LINE__);
    }

    /* A bad backend is refused rather than dereferenced. */
    check(eos_storage_save_pattern(NULL, 0, 0, &saved) < 0, "no backend", __LINE__);
    check(eos_storage_load_pattern(NULL, 0, 0, &loaded) < 0, "no backend load",
          __LINE__);
}


void run_storage(void) {

    test_sync();
    test_storage_mount_status();
    test_storage();
}


/*----- End of file --------------------------------------------------*/
