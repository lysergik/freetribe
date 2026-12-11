#include "cmd/program_loader.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#define TEST_DDR ((uint8_t *)0x10000000u)
#define TEST_DDR_SIZE 0x2000u

static unsigned int checks;

#define CHECK(condition)                                                       \
    do {                                                                       \
        checks++;                                                              \
        if (!(condition)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,           \
                    #condition);                                               \
            return 1;                                                          \
        }                                                                      \
    } while (0)

static const uint8_t *g_source;
static uint32_t g_source_size;

static uint32_t read_source(void *dst, uint32_t src, uint32_t nbytes)
{
    if (src > g_source_size) {
        return 0;
    }
    if (nbytes > g_source_size - src) {
        nbytes = g_source_size - src;
    }
    memcpy(dst, g_source + src, nbytes);
    return nbytes;
}

static void use_source(const void *data, uint32_t size)
{
    g_source = (const uint8_t *)data;
    g_source_size = size;
}

static void put_le16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

static void put_le32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

static int test_raw(void)
{
    uint8_t image[0x60];
    struct progldr loader = {read_source, sizeof(image)};
    struct program program;

    memset(image, 0xA5, sizeof(image));
    memcpy(&image[0x20], "FTKERNL1", 8);
    memcpy(&image[0x28], "00000001", 8);
    memcpy(&image[0x30], "00000020", 8);

    use_source(image, sizeof(image));
    CHECK(program_identify(&loader, &program) == PROGRAM_VALID_RAW);
    CHECK(program.entry == (u32)(uintptr_t)TEST_DDR);
    CHECK(program.num_segments == 1u);
    CHECK(program.segments[0].foffset == 0u);
    CHECK(program.segments[0].vaddr == (u32)(uintptr_t)TEST_DDR);
    CHECK(program.segments[0].file_size == 0x20u);
    CHECK(program.segments[0].mem_size == 0x20u);

    memset(TEST_DDR, 0, 0x20);
    CHECK(program_load(&loader, &program) == PROGRAM_OK);
    CHECK(TEST_DDR[0] == 0xA5u);
    CHECK(TEST_DDR[0x1Fu] == 0xA5u);

    return 0;
}

static int test_raw_rejects(void)
{
    uint8_t image[0x60];
    struct progldr loader = {read_source, sizeof(image)};
    struct program program;

    memset(image, 0, sizeof(image));
    memcpy(&image[0x20], "FTKERNL1", 8);
    memcpy(&image[0x28], "00000001", 8);
    memcpy(&image[0x30], "00000020", 8);

    use_source(image, sizeof(image));
    image[0x28] = '2';
    CHECK(program_identify(&loader, &program) == PROGRAM_ERR_INVALID);

    image[0x28] = '0';
    image[0x30] = '1';
    CHECK(program_identify(&loader, &program) == PROGRAM_ERR_INVALID);

    image[0x30] = '0';
    image[0x20] = 'X';
    CHECK(program_identify(&loader, &program) == PROGRAM_ERR_INVALID);

    use_source(image, 63u);
    loader.source_size = 63u;
    CHECK(program_identify(&loader, &program) == PROGRAM_ERR_INVALID);

    return 0;
}

static int test_elf(void)
{
    uint8_t image[0x58];
    struct progldr loader = {read_source, sizeof(image)};
    struct program program;
    uint8_t *ehdr = &image[0x10];
    uint8_t *phdr = &image[0x34];

    memset(image, 0, sizeof(image));
    memcpy(image, "\x7F" "ELF\x01\x01\x01\x00", 8);

    put_le16(&ehdr[0], 2u);             /* ET_EXEC */
    put_le16(&ehdr[2], 0x28u);          /* EM_ARM */
    put_le32(&ehdr[4], 1u);             /* version */
    put_le32(&ehdr[8], (u32)(uintptr_t)TEST_DDR); /* entry */
    put_le32(&ehdr[12], 0x34u);         /* phoff */
    put_le16(&ehdr[24], 0x34u);         /* ehsize */
    put_le16(&ehdr[26], 32u);           /* phentsize */
    put_le16(&ehdr[28], 1u);            /* phnum */

    put_le32(&phdr[0], 1u);             /* PT_LOAD */
    put_le32(&phdr[4], 0x54u);          /* offset */
    put_le32(&phdr[8], (u32)(uintptr_t)TEST_DDR); /* vaddr */
    put_le32(&phdr[16], 4u);            /* filesz */
    put_le32(&phdr[20], 4u);            /* memsz */

    use_source(image, sizeof(image));
    CHECK(program_identify(&loader, &program) == PROGRAM_VALID_ELF);
    CHECK(program.entry == (u32)(uintptr_t)TEST_DDR);
    CHECK(program.num_segments == 1u);
    CHECK(program.segments[0].vaddr == (u32)(uintptr_t)TEST_DDR);
    CHECK(program.segments[0].foffset == 0x54u);
    CHECK(program.segments[0].file_size == 4u);

    return 0;
}

static int test_vsb(void)
{
    static const uint8_t image[] = {
        0x4B, 0x4F, 0x52, 0x47, 0x20, 0x53, 0x59, 0x53, 0x54, 0x45, 0x4D,
        0x20, 0x46, 0x49, 0x4C, 0x45, 0x45, 0x32
    };
    struct progldr loader = {read_source, sizeof(image)};
    struct program program;

    use_source(image, sizeof(image));
    CHECK(program_identify(&loader, &program) == PROGRAM_VALID_VSB);
    CHECK(program.entry == 0xC0000000u);
    CHECK(program.num_segments == 1u);

    return 0;
}

static int test_invalid(void)
{
    static const uint8_t image[18] = {0};
    struct progldr loader = {read_source, sizeof(image)};
    struct program program;

    use_source(image, sizeof(image));
    CHECK(program_identify(&loader, &program) == PROGRAM_ERR_INVALID);

    return 0;
}

void handoff_program(u32 entry) __attribute__((noreturn));
void handoff_program(u32 entry)
{
    (void)entry;
    __builtin_trap();
}

int main(void)
{
    void *mapped = mmap((void *)TEST_DDR, TEST_DDR_SIZE,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    if (mapped == MAP_FAILED) {
        perror("mmap");
        return 1;
    }

    if (test_raw() || test_raw_rejects() || test_elf() || test_vsb() ||
        test_invalid()) {
        return 1;
    }

    printf("program loader: %u checks\n", checks);
    return 0;
}
