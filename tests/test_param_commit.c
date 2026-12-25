/*
 * Run from the repository root:
 * cc -std=c11 -Iflash_eeprom tests/test_param_commit.c flash_eeprom/syn_param.c flash_eeprom/syn_crc.c -o test_param_commit
 * ./test_param_commit
 */
#include "syn_param.h"
#include <assert.h>
#include <string.h>

enum { PAGE_SIZE = 4096, SLOT_SIZE = 32, HEADER_SIZE = 16, DOUBLEWORD = 8 };
static uint8_t flash[2 * PAGE_SIZE];
static uint32_t fail_addr = UINT32_MAX;

uint32_t syn_port_flash_sector_size(uint32_t addr)
{
    (void)addr;
    return PAGE_SIZE;
}

SYN_Status syn_port_flash_read(uint32_t addr, void *data, size_t len)
{
    assert(addr < sizeof flash && len <= sizeof flash - addr);
    memcpy(data, flash + addr, len);
    return SYN_OK;
}

SYN_Status syn_port_flash_erase(uint32_t addr)
{
    assert(addr == 0 || addr == PAGE_SIZE);
    memset(flash + addr, 0xff, PAGE_SIZE);
    return SYN_OK;
}

SYN_Status syn_port_flash_write(uint32_t addr, const void *data, size_t len)
{
    assert(addr % DOUBLEWORD == 0 && len % DOUBLEWORD == 0);
    assert(addr < sizeof flash && len <= sizeof flash - addr);
    for (size_t i = 0; i < len; i += DOUBLEWORD) {
        if (addr + i == fail_addr) {
            return SYN_ERROR;
        }
        memcpy(flash + addr + i, (const uint8_t *)data + i, DOUBLEWORD);
    }
    return SYN_OK;
}

int main(void)
{
    SYN_ParamStore store;
    uint64_t value = 10;
    memset(flash, 0xff, sizeof flash);
    assert(syn_param_init(&store, 0, 2, sizeof value) == SYN_ERROR);
    assert(store.slot_size == SLOT_SIZE);
    assert(syn_param_save(&store, &value) == SYN_OK);

    /* Existing records have zero padding. They must still load. */
    memset(flash + DOUBLEWORD, 0, HEADER_SIZE - DOUBLEWORD);
    assert(syn_param_init(&store, 0, 2, sizeof value) == SYN_OK);
    assert(syn_param_load(&store, &value) == SYN_OK && value == 10);

    /* A write to slot 1's padding would fail after its header became valid. */
    fail_addr = SLOT_SIZE + DOUBLEWORD;
    value = 20;
    SYN_Status result = syn_param_save(&store, &value);
    value = 30;
    assert(syn_param_save(&store, &value) == SYN_OK);
    assert(syn_param_init(&store, 0, 2, sizeof value) == SYN_OK);
    assert(syn_param_load(&store, &value) == SYN_OK && value == 30);
    assert(result == SYN_OK && store.next_seq == 4);
    for (unsigned i = DOUBLEWORD; i < HEADER_SIZE; ++i) {
        assert(flash[SLOT_SIZE + i] == 0xff);
    }

    /* A failed commit leaves only a payload. Skip that slot on the next save. */
    fail_addr = 3 * SLOT_SIZE;
    value = 40;
    assert(syn_param_save(&store, &value) == SYN_ERROR);
    assert(syn_param_init(&store, 0, 2, sizeof value) == SYN_OK);
    assert(syn_param_load(&store, &value) == SYN_OK && value == 30);
    value = 50;
    assert(syn_param_save(&store, &value) == SYN_OK && store.active_slot == 4);
    assert(syn_param_init(&store, 0, 2, sizeof value) == SYN_OK);
    assert(syn_param_load(&store, &value) == SYN_OK && value == 50);
    puts("Parameter commit tests passed");
    return 0;
}
