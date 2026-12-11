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
 along with this program.  If not, see <https://www.gnu.org/licenses/>.

----------------------------------------------------------------------*/

/**
 * @file    test_project.c
 *
 * @brief   Project model, file, storage, COLLECT and a power-cycle reload.
 */

#include "test_host.h"

#include "eos_project.h"

/*----- Macros -------------------------------------------------------*/

#define PROJ_RAM_FILES 24u
#define PROJ_RAM_SIZE (8u * 1024u)
#define PROJ_MEM_SIZE 1024u

/*----- Typedefs -----------------------------------------------------*/

typedef struct {
    char name[24];
    uint32_t length;
    uint32_t pos;
    bool used;
    uint8_t data[PROJ_RAM_SIZE];
} t_proj_ram;

struct t_eos_file {
    t_proj_ram *ram;
};

typedef struct {
    uint8_t data[PROJ_MEM_SIZE];
    uint32_t length;
    uint32_t pos;
} t_proj_mem;

/*----- Static variable definitions ----------------------------------*/

static t_proj_ram g_proj_files[PROJ_RAM_FILES];
static t_proj_ram g_proj_backup[PROJ_RAM_FILES];
static bool g_proj_full;

/*----- Static function prototypes -----------------------------------*/

static int _mem_write(void *ctx, const uint8_t *data, uint32_t length);
static int _mem_read(void *ctx, uint8_t *data, uint32_t length);
static void _build_project(t_eos_project *project);
static void _test_model(void);
static void _test_file(void);
static void _test_storage(void);
static void _test_power_cycle(void);

/*----- Static function implementations ------------------------------*/

static int _mem_write(void *ctx, const uint8_t *data, uint32_t length) {

    t_proj_mem *memory = (t_proj_mem *)ctx;

    if ((memory == NULL) ||
        ((memory->length + length) > PROJ_MEM_SIZE)) {
        return -1;
    }

    memcpy(memory->data + memory->length, data, length);
    memory->length += length;

    return 0;
}

static int _mem_read(void *ctx, uint8_t *data, uint32_t length) {

    t_proj_mem *memory = (t_proj_mem *)ctx;

    if ((memory == NULL) ||
        ((memory->pos + length) > memory->length)) {
        return -1;
    }

    memcpy(data, memory->data + memory->pos, length);
    memory->pos += length;

    return 0;
}

static void _build_project(t_eos_project *project) {

    eos_project_init(project);
    snprintf(project->name, sizeof(project->name), "%s", "LIVE SET");
    project->bpm = 128u;
    project->root = 4u;
    project->scale = 2u;

    check(eos_project_add_pattern(project, 0u), "pattern 0 is added",
          __LINE__);
    check(eos_project_add_pattern(project, 7u), "pattern 7 is added",
          __LINE__);
    check(eos_project_add_pattern(project, 200u), "pattern 200 is added",
          __LINE__);
    check(project->pattern_count == 3u, "the project holds three patterns",
          __LINE__);
    check(eos_project_add_song(project, 1u), "song 1 is added", __LINE__);
    check(eos_project_add_song(project, 31u), "song 31 is added", __LINE__);
    check(project->song_count == 2u, "the project holds two songs", __LINE__);
    check(eos_project_add_sample(project, 0u), "sample 0 is added", __LINE__);
    check(eos_project_add_sample(project, 63u), "sample 63 is added",
          __LINE__);
    check(project->sample_count == 2u, "the project holds two samples",
          __LINE__);
    check(eos_project_valid(project), "the project is valid", __LINE__);
}

static void _test_model(void) {

    t_eos_project project;

    _build_project(&project);

    check(eos_project_add_pattern(&project, 7u),
          "a duplicate pattern is already in the set", __LINE__);
    check(project.pattern_count == 3u, "a duplicate does not grow the list",
          __LINE__);
    check(!eos_project_add_pattern(&project, EOS_PROJECT_PATTERN_MAX),
          "an out-of-range pattern is refused", __LINE__);
    check(!eos_project_add_song(&project, EOS_PROJECT_SONG_MAX),
          "an out-of-range song is refused", __LINE__);
    check(!eos_project_add_sample(&project, EOS_PROJECT_SAMPLE_MAX),
          "an out-of-range sample is refused", __LINE__);
    check(!eos_project_add_pattern(NULL, 0u), "a null project is refused",
          __LINE__);
    check(!eos_project_valid(NULL), "a null project is not valid", __LINE__);

    project.bpm = 19u;
    check(!eos_project_valid(&project), "a slow tempo is refused", __LINE__);
    project.bpm = 301u;
    check(!eos_project_valid(&project), "a fast tempo is refused", __LINE__);
    project.bpm = 128u;

    project.root = 12u;
    check(!eos_project_valid(&project), "root 12 is refused", __LINE__);
    project.root = 0u;

    project.scale = EOS_PROJECT_SCALE_MAX;
    check(!eos_project_valid(&project), "scale 16 is refused", __LINE__);
    project.scale = 0u;

    project.name[0] = '\0';
    check(!eos_project_valid(&project), "an empty name is refused", __LINE__);
    snprintf(project.name, sizeof(project.name), "%s", "LIVE SET");

    project.pattern_count = EOS_PROJECT_PATTERN_MAX + 1u;
    check(!eos_project_valid(&project), "too many patterns are refused",
          __LINE__);
    project.pattern_count = 3u;

    project.patterns[0] = EOS_PROJECT_PATTERN_MAX;
    check(!eos_project_valid(&project), "an out-of-range slot is refused",
          __LINE__);
    project.patterns[0] = 0u;

    project.song_count = EOS_PROJECT_SONG_MAX + 1u;
    check(!eos_project_valid(&project), "too many songs are refused",
          __LINE__);
    project.song_count = 2u;

    project.sample_count = EOS_PROJECT_SAMPLE_MAX + 1u;
    check(!eos_project_valid(&project), "too many samples are refused",
          __LINE__);
    project.sample_count = 2u;

    check(eos_project_valid(&project), "the project is valid again",
          __LINE__);
}

static void _test_file(void) {

    t_proj_mem memory;
    t_eos_project project;
    t_eos_project read;
    uint32_t good_length;

    memset(&memory, 0, sizeof(memory));
    _build_project(&project);

    check(eos_project_write(&project, _mem_write, &memory) == 0,
          "the project writes", __LINE__);
    check(memory.length == (8u + 2u + 2u + EOS_PROJECT_PAYLOAD_LEN + 4u),
          "the file has the fixed payload length", __LINE__);

    good_length = memory.length;
    memory.pos = 0;

    memset(&read, 0, sizeof(read));

    check(eos_project_read(&read, _mem_read, &memory) == 0,
          "the project reads back", __LINE__);
    check(strcmp(read.name, project.name) == 0, "the name round trips",
          __LINE__);
    check(read.bpm == project.bpm, "the tempo round trips", __LINE__);
    check((read.root == project.root) && (read.scale == project.scale),
          "the key round trips", __LINE__);
    check(read.pattern_count == project.pattern_count,
          "the pattern count round trips", __LINE__);
    check((read.patterns[0] == 0u) && (read.patterns[1] == 7u) &&
              (read.patterns[2] == 200u),
          "the pattern slots round trip", __LINE__);
    check((read.songs[0] == 1u) && (read.songs[1] == 31u),
          "the song slots round trip", __LINE__);
    check((read.samples[0] == 0u) && (read.samples[1] == 63u),
          "the sample slots round trip", __LINE__);

    memory.pos = 0;
    memory.length = 2u;
    check(eos_project_read(&read, _mem_read, &memory) == -2,
          "a short header is refused", __LINE__);
    check((read.pattern_count == 0u) && (read.bpm == 120u),
          "a short header leaves an empty project", __LINE__);

    memory.pos = 0;
    memory.length = good_length - 1u;
    check(eos_project_read(&read, _mem_read, &memory) == -2,
          "a short payload is refused", __LINE__);

    memory.length = good_length;
    memory.pos = 0;
    memory.data[0] = 'X';
    check(eos_project_read(&read, _mem_read, &memory) == -3,
          "a bad magic is refused", __LINE__);
    memory.data[0] = 'E';

    memory.pos = 0;
    memory.data[8] = (uint8_t)(memory.data[8] + 1u);
    check(eos_project_read(&read, _mem_read, &memory) == -4,
          "another version is refused", __LINE__);
    memory.data[8] = (uint8_t)(memory.data[8] - 1u);

    memory.pos = 0;
    memory.data[10] = 0u;
    memory.data[11] = 0u;
    check(eos_project_read(&read, _mem_read, &memory) == -5,
          "another payload length is refused", __LINE__);
    memory.data[10] = (uint8_t)(EOS_PROJECT_PAYLOAD_LEN & 0xffu);
    memory.data[11] = (uint8_t)((EOS_PROJECT_PAYLOAD_LEN >> 8) & 0xffu);

    memory.pos = 0;
    memory.data[good_length - 1u] ^= 0xffu;
    check(eos_project_read(&read, _mem_read, &memory) == -6,
          "a bad CRC is refused", __LINE__);
    memory.data[good_length - 1u] ^= 0xffu;

    check(eos_project_write(NULL, _mem_write, &memory) == -1,
          "a null project does not write", __LINE__);
    check(eos_project_write(&project, NULL, &memory) == -1,
          "a null sink does not write", __LINE__);
    check(eos_project_read(NULL, _mem_read, &memory) == -1,
          "a null target does not read", __LINE__);
    check(eos_project_read(&read, NULL, &memory) == -1,
          "a null source does not read", __LINE__);

    project.bpm = 5u;
    memory.length = 0u;
    check(eos_project_write(&project, _mem_write, &memory) ==
              EOS_PATCH_E_INVALID,
          "an invalid project does not write", __LINE__);
}

static const char *_proj_name(const char *path) {

    const char *slash = strrchr(path, '/');

    return (slash != NULL) ? (slash + 1) : path;
}

static t_proj_ram *_proj_find(const char *path) {

    const char *name = _proj_name(path);
    uint8_t i;

    for (i = 0; i < PROJ_RAM_FILES; i++) {
        if (g_proj_files[i].used &&
            (strcmp(g_proj_files[i].name, name) == 0)) {
            return &g_proj_files[i];
        }
    }

    return NULL;
}

static t_proj_ram *_proj_new(void) {

    uint8_t i;

    for (i = 0; i < PROJ_RAM_FILES; i++) {
        if (!g_proj_files[i].used) {
            return &g_proj_files[i];
        }
    }

    return NULL;
}

static t_eos_file *_proj_open(void *ctx, const char *path, bool write) {

    static struct t_eos_file file;
    t_proj_ram *ram;

    (void)ctx;

    if (write) {

        ram = _proj_find(path);

        if (ram == NULL) {
            ram = _proj_new();
        }

        if (ram == NULL) {
            return NULL;
        }

        snprintf(ram->name, sizeof(ram->name), "%s", _proj_name(path));
        ram->length = 0u;
        ram->pos = 0u;
        ram->used = true;
    } else {

        ram = _proj_find(path);

        if (ram == NULL) {
            return NULL;
        }

        ram->pos = 0u;
    }

    file.ram = ram;

    return &file;
}

static int _proj_read(t_eos_file *file, uint8_t *data, uint32_t length) {

    if ((file->ram->pos + length) > file->ram->length) {
        return -1;
    }

    memcpy(data, &file->ram->data[file->ram->pos], length);
    file->ram->pos += length;

    return 0;
}

static int _proj_write(t_eos_file *file, const uint8_t *data,
                       uint32_t length) {

    if ((file->ram->pos + length) > PROJ_RAM_SIZE) {
        return -1;
    }

    memcpy(&file->ram->data[file->ram->pos], data, length);
    file->ram->pos += length;

    if (file->ram->pos > file->ram->length) {
        file->ram->length = file->ram->pos;
    }

    return 0;
}

static int _proj_close(t_eos_file *file) {

    (void)file;

    return 0;
}

static bool _proj_exists(void *ctx, const char *path) {

    (void)ctx;

    return _proj_find(path) != NULL;
}

static int _proj_remove(void *ctx, const char *path) {

    t_proj_ram *ram = _proj_find(path);

    (void)ctx;

    if (ram != NULL) {
        ram->used = false;
        ram->length = 0u;
        ram->pos = 0u;
    }

    return 0;
}

static int _proj_rename(void *ctx, const char *from, const char *to) {

    t_proj_ram *ram = _proj_find(from);

    (void)ctx;

    if ((ram == NULL) || (_proj_find(to) != NULL)) {
        return -1;
    }

    snprintf(ram->name, sizeof(ram->name), "%s", _proj_name(to));

    return 0;
}

static int _proj_free_space(void *ctx, uint64_t *bytes) {

    (void)ctx;

    *bytes = g_proj_full ? 0u : (8u * 1024u * 1024u);

    return 0;
}

static int _proj_list(void *ctx, void (*visit)(void *user, const char *name),
                      void *user) {

    uint8_t i;

    (void)ctx;

    for (i = 0; i < PROJ_RAM_FILES; i++) {
        if (g_proj_files[i].used) {
            visit(user, g_proj_files[i].name);
        }
    }

    return 0;
}

static const t_eos_storage g_proj_storage = {
    "test-project-ram",
    _proj_open,
    _proj_read,
    _proj_write,
    _proj_close,
    _proj_exists,
    _proj_remove,
    _proj_rename,
    _proj_free_space,
    _proj_list,
    NULL,
    NULL
};

static void _proj_reset(void) {

    memset(g_proj_files, 0, sizeof(g_proj_files));
    g_proj_full = false;
}

static void _proj_put(const char *name, const uint8_t *data, uint32_t length) {

    t_eos_file *file = _proj_open(NULL, name, true);

    if (file == NULL) {
        return;
    }

    if (length > 0u) {
        (void)_proj_write(file, data, length);
    }

    (void)_proj_close(file);
}

static void _test_storage(void) {

    t_eos_project first;
    t_eos_project second;
    t_eos_project loaded;
    const t_eos_storage *storage = &g_proj_storage;
    char path[EOS_STORAGE_PATH_LEN];
    uint8_t last = 0xffu;
    uint8_t marker[2];

    _proj_reset();
    _build_project(&first);

    eos_storage_project_path(path, sizeof(path), 3u);
    check(strcmp(path, "/EOS/PRJ_003.eosproj") == 0,
          "the project path is fixed", __LINE__);

    check(eos_storage_save_project(storage, 0, 3u, &first) ==
              EOS_STORAGE_OK,
          "the project saves", __LINE__);
    check(eos_storage_has_project(storage, 0, 3u),
          "the saved slot holds a project", __LINE__);
    check(eos_storage_last_project(storage, 0, &last) && (last == 3u),
          "the save becomes the last project", __LINE__);

    memset(&loaded, 0, sizeof(loaded));
    check(eos_storage_load_project(storage, 0, 3u, &loaded) ==
              EOS_STORAGE_OK,
          "the project loads", __LINE__);
    check((strcmp(loaded.name, "LIVE SET") == 0) && (loaded.bpm == 128u),
          "the loaded project keeps its name and tempo", __LINE__);
    check(loaded.pattern_count == 3u, "the loaded project keeps its patterns",
          __LINE__);

    _build_project(&second);
    snprintf(second.name, sizeof(second.name), "%s", "SECOND");
    second.bpm = 90u;

    check(eos_storage_save_project(storage, 0, 5u, &second) ==
              EOS_STORAGE_OK,
          "a second project saves", __LINE__);
    check(eos_storage_last_project(storage, 0, &last) && (last == 5u),
          "the newest save is the last project", __LINE__);
    check(eos_storage_load_project(storage, 0, 3u, &loaded) ==
              EOS_STORAGE_OK,
          "the first slot still loads", __LINE__);
    check(loaded.bpm == 128u, "the first slot is unchanged", __LINE__);

    check(eos_storage_save_project(storage, 0, 3u, &second) ==
              EOS_STORAGE_OK,
          "the first slot is overwritten", __LINE__);
    check(eos_storage_load_project(storage, 0, 3u, &loaded) ==
              EOS_STORAGE_OK,
          "the overwritten slot loads", __LINE__);
    check((loaded.bpm == 90u) && (strcmp(loaded.name, "SECOND") == 0),
          "the overwrite replaced the old project", __LINE__);

    check(eos_storage_erase_project(storage, 0, 3u) == EOS_STORAGE_OK,
          "the project erases", __LINE__);
    check(!eos_storage_has_project(storage, 0, 3u),
          "the erased slot is empty", __LINE__);
    check(eos_storage_load_project(storage, 0, 3u, &loaded) ==
              EOS_STORAGE_E_OPEN,
          "the erased slot does not load", __LINE__);
    check(eos_storage_erase_project(storage, 0, 3u) == EOS_STORAGE_OK,
          "erasing an empty slot succeeds", __LINE__);
    check(eos_storage_has_project(storage, 0, EOS_STORAGE_PROJECT_SLOTS) ==
              false,
          "an out-of-range slot has no project", __LINE__);

    first.bpm = 5u;
    check(eos_storage_save_project(storage, 0, 1u, &first) ==
              EOS_PATCH_E_INVALID,
          "an invalid project does not save", __LINE__);
    check(!eos_storage_has_project(storage, 0, 1u),
          "a failed save leaves no file", __LINE__);

    _build_project(&first);
    g_proj_full = true;
    check(eos_storage_save_project(storage, 0, 1u, &first) ==
              EOS_STORAGE_E_NOSPACE,
          "a full card refuses the save", __LINE__);
    check(!eos_storage_has_project(storage, 0, 1u),
          "a full card leaves no file", __LINE__);
    g_proj_full = false;

    /* COLLECT reads the file names the card lists. */
    _proj_reset();
    {
        static const uint8_t empty[1] = {0u};

        _proj_put("/EOS/PAT_007.eospat", empty, 0u);
        _proj_put("/EOS/PAT_200.eospat", empty, 0u);
        _proj_put("/EOS/PAT_007.bak", empty, 0u);
        _proj_put("/EOS/SONG_002.eosong", empty, 0u);
        _proj_put("/EOS/SONG_99.eosong", empty, 0u);
        _proj_put("/EOS/SMP_009.wav", empty, 0u);
        _proj_put("/EOS/SMP_064.wav", empty, 0u);
        _proj_put("/EOS/JUNK.txt", empty, 0u);
    }

    _build_project(&first);
    check(eos_storage_collect_project(storage, 0, &first) ==
              EOS_STORAGE_OK,
          "COLLECT runs on a RAM card", __LINE__);
    check((first.pattern_count == 2u) && (first.patterns[0] == 7u) &&
              (first.patterns[1] == 200u),
          "COLLECT finds the pattern files", __LINE__);
    check((first.song_count == 1u) && (first.songs[0] == 2u),
          "COLLECT finds the song files", __LINE__);
    check((first.sample_count == 1u) && (first.samples[0] == 9u),
          "COLLECT finds the sample files", __LINE__);
    check((first.bpm == 128u) && (strcmp(first.name, "LIVE SET") == 0),
          "COLLECT keeps the project settings", __LINE__);

    /* The collect fixtures filled the card; free one file for the pointer. */
    (void)_proj_remove(NULL, "/EOS/JUNK.txt");

    check(eos_storage_set_last_project(storage, 0, 9u) == EOS_STORAGE_OK,
          "the last project is set", __LINE__);
    check(eos_storage_last_project(storage, 0, &last) && (last == 9u),
          "the last project reads back", __LINE__);
    check(eos_storage_set_last_project(storage, 0,
                                       EOS_STORAGE_PROJECT_SLOTS) ==
              EOS_STORAGE_E_ARG,
          "an out-of-range last project is refused", __LINE__);

    marker[0] = 9u;
    marker[1] = 0u;
    _proj_put("/EOS/PRJ.LAST", marker, sizeof(marker));
    check(!eos_storage_last_project(storage, 0, &last),
          "a torn last pointer is refused", __LINE__);

    /* A power cut after the old project moved aside leaves only the backup;
     * recovery puts it back and the last project still loads. */
    {
        _proj_reset();
        _build_project(&first);

        check(eos_storage_save_project(storage, 0, 3u, &first) ==
                  EOS_STORAGE_OK,
              "the project to interrupt saves", __LINE__);
        check(_proj_rename(NULL, "/EOS/PRJ_003.eosproj",
                           "/EOS/PRJ_003.bak") == 0,
              "the interrupted project leaves a backup", __LINE__);
        check(!eos_storage_has_project(storage, 0, 3u),
              "the interrupted slot has no live project", __LINE__);

        check(eos_storage_recover(storage, 0) == EOS_STORAGE_OK,
              "project recovery runs", __LINE__);
        check(eos_storage_has_project(storage, 0, 3u),
              "the project backup is restored", __LINE__);
        check(!_proj_exists(NULL, "/EOS/PRJ_003.bak"),
              "the project backup is consumed", __LINE__);

        memset(&loaded, 0, sizeof(loaded));
        check(eos_storage_load_project(storage, 0, 3u, &loaded) ==
                  EOS_STORAGE_OK,
              "the recovered project loads", __LINE__);
        check((strcmp(loaded.name, "LIVE SET") == 0) &&
                  (loaded.bpm == 128u),
              "the recovered project keeps its settings", __LINE__);
    }

    /* A backup beside a live project is stale: the live file wins. */
    {
        t_proj_ram *live;

        _proj_reset();
        _build_project(&first);

        check(eos_storage_save_project(storage, 0, 4u, &first) ==
                  EOS_STORAGE_OK,
              "the project with a stale backup saves", __LINE__);

        live = _proj_find("/EOS/PRJ_004.eosproj");
        check(live != NULL, "the live project is on the card", __LINE__);

        if (live != NULL) {
            _proj_put("/EOS/PRJ_004.bak", live->data, live->length);
        }

        check(_proj_exists(NULL, "/EOS/PRJ_004.bak"),
              "the stale project backup exists", __LINE__);
        check(eos_storage_recover(storage, 0) == EOS_STORAGE_OK,
              "stale project recovery runs", __LINE__);
        check(eos_storage_has_project(storage, 0, 4u),
              "the live project survives", __LINE__);
        check(!_proj_exists(NULL, "/EOS/PRJ_004.bak"),
              "the stale project backup is removed", __LINE__);
    }

    /* A temporary is never a project; recovery only removes it. */
    {
        static const uint8_t junk[1] = {0u};

        _proj_reset();
        _proj_put("/EOS/PRJ_006.tmp", junk, sizeof(junk));
        check(_proj_exists(NULL, "/EOS/PRJ_006.tmp"),
              "a stray project temporary exists", __LINE__);

        check(eos_storage_recover(storage, 0) == EOS_STORAGE_OK,
              "project temporary recovery runs", __LINE__);
        check(!_proj_exists(NULL, "/EOS/PRJ_006.tmp"),
              "the project temporary is removed", __LINE__);
        check(!eos_storage_has_project(storage, 0, 6u),
              "a temporary is not a project", __LINE__);
    }

    /* More than one recovery batch: ten project backups are restored. */
    {
        char path[EOS_STORAGE_PATH_LEN];
        char backup[EOS_STORAGE_PATH_LEN];
        uint8_t slot;
        bool saved_all = true;
        bool staged_all = true;
        bool restored_all = true;

        _proj_reset();
        _build_project(&first);

        for (slot = 0u; slot < 10u; slot++) {
            saved_all = saved_all &&
                        (eos_storage_save_project(storage, 0, slot, &first) ==
                         EOS_STORAGE_OK);
            eos_storage_project_path(path, sizeof(path), slot);
            eos_storage_project_backup_path(backup, sizeof(backup), slot);
            staged_all = staged_all && (_proj_rename(NULL, path, backup) == 0);
        }

        check(saved_all, "ten projects save before recovery", __LINE__);
        check(staged_all, "ten projects become backups", __LINE__);

        check(eos_storage_recover(storage, 0) == EOS_STORAGE_OK,
              "project recovery handles more than eight backups", __LINE__);

        for (slot = 0u; slot < 10u; slot++) {
            eos_storage_project_backup_path(backup, sizeof(backup), slot);
            restored_all = restored_all &&
                           eos_storage_has_project(storage, 0, slot) &&
                           !_proj_exists(NULL, backup);
        }

        check(restored_all, "all ten project backups were restored",
              __LINE__);
    }
}

static void _test_power_cycle(void) {

    t_eos_project project;
    t_eos_project loaded;
    const t_eos_storage *storage = &g_proj_storage;
    uint8_t last = 0xffu;

    _proj_reset();
    _build_project(&project);
    snprintf(project.name, sizeof(project.name), "%s", "POWER SET");
    project.bpm = 137u;

    check(eos_storage_save_project(storage, 0, 6u, &project) ==
              EOS_STORAGE_OK,
          "the power-cycle project saves", __LINE__);

    memcpy(g_proj_backup, g_proj_files, sizeof(g_proj_files));

    /* A power cut loses the RAM card; the card image is what is left. */
    _proj_reset();
    memcpy(g_proj_files, g_proj_backup, sizeof(g_proj_files));

    check(eos_storage_last_project(storage, 0, &last) && (last == 6u),
          "the last project survives the cycle", __LINE__);
    check(eos_storage_load_project(storage, 0, last, &loaded) ==
              EOS_STORAGE_OK,
          "the project loads after the cycle", __LINE__);
    check((strcmp(loaded.name, "POWER SET") == 0) && (loaded.bpm == 137u),
          "the project keeps its settings", __LINE__);
    check(loaded.pattern_count == 3u, "the project keeps its slots",
          __LINE__);

    _proj_reset();
    check(!eos_storage_last_project(storage, 0, &last),
          "an empty card has no last project", __LINE__);
}

/*----- Extern function implementations ------------------------------*/

void run_project(void) {

    _test_model();
    _test_file();
    _test_storage();
    _test_power_cycle();
}

/*----- End of file --------------------------------------------------*/
