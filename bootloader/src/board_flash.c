#include "board_api.h"
#include "boot_flag.h"
#include "at32f435_437.h"
#include <string.h>

#define APP_SECTOR_COUNT (APP_SIZE / FLASH_SECTOR)
#define FLASH_BLOCK      (64u * 1024u)
#define APP_BLOCK_COUNT  ((APP_SIZE + FLASH_BLOCK - 1u) / FLASH_BLOCK)

#define BLOCK_MODE_UNKNOWN      0u
#define BLOCK_MODE_ERASE_WHOLE  1u
#define BLOCK_MODE_COMPARE      2u

static uint8_t erased_sectors[(APP_SECTOR_COUNT + 7u) / 8u];
static uint8_t erased_blocks[(APP_BLOCK_COUNT + 7u) / 8u];
static uint8_t block_mode[APP_BLOCK_COUNT];
static bool flash_error;

bool board_flash_has_error(void) {
    return flash_error;
}

void board_flash_init(void) {
    memset(erased_sectors, 0, sizeof(erased_sectors));
    memset(erased_blocks, 0, sizeof(erased_blocks));
    memset(block_mode, BLOCK_MODE_UNKNOWN, sizeof(block_mode));
    flash_error = false;
}

static bool sector_is_erased(uint32_t index) {
    return (erased_sectors[index >> 3] & (uint8_t)(1u << (index & 7u))) != 0;
}

static void sector_mark_erased(uint32_t index) {
    erased_sectors[index >> 3] |= (uint8_t)(1u << (index & 7u));
}

static bool block_is_erased(uint32_t index) {
    return (erased_blocks[index >> 3] & (uint8_t)(1u << (index & 7u))) != 0;
}

static void block_mark_erased(uint32_t index) {
    erased_blocks[index >> 3] |= (uint8_t)(1u << (index & 7u));
}

/* 块擦除会毁掉整块 64 KB，含设置区的最后一块必须保持按 2 KB 扇区擦除 */
static bool block_can_erase(uint32_t address) {
    return (address + FLASH_BLOCK) <= SETTINGS_ADDR;
}

static bool flash_content_is(uint32_t address, uint8_t const *data, size_t size) {
    return memcmp((void const *)address, data, size) == 0;
}

static bool flash_block_write(uint32_t address, uint8_t const *data, size_t size) {
    size_t offset = 0;

    while (offset < size) {
        uint32_t chunk_address = address + offset;
        uint32_t sector_address = chunk_address & ~(FLASH_SECTOR - 1u);
        uint32_t block_address = APP_START + ((chunk_address - APP_START) / FLASH_BLOCK) * FLASH_BLOCK;
        uint32_t block_index = (block_address - APP_START) / FLASH_BLOCK;
        uint32_t sector_index = (sector_address - APP_START) / FLASH_SECTOR;
        size_t chunk_size = FLASH_SECTOR - (chunk_address - sector_address);

        if (chunk_size > (size - offset)) {
            chunk_size = size - offset;
        }

        if (block_mode[block_index] == BLOCK_MODE_UNKNOWN) {
            if ((chunk_size == FLASH_SECTOR) &&
                flash_content_is(sector_address, data + offset, FLASH_SECTOR)) {
                block_mode[block_index] = BLOCK_MODE_COMPARE;
            } else if (block_can_erase(block_address)) {
                block_mode[block_index] = BLOCK_MODE_ERASE_WHOLE;
            } else {
                block_mode[block_index] = BLOCK_MODE_COMPARE;
            }
        }

        if (block_mode[block_index] == BLOCK_MODE_ERASE_WHOLE) {
            if (!block_is_erased(block_index)) {
                if (flash_block_erase(block_address) != FLASH_OPERATE_DONE) {
                    return false;
                }
                block_mark_erased(block_index);
                board_wdt_feed();
            }
        } else {
            /* 整扇区内容没变就整段跳过，否则擦除该扇区后写入 */
            if ((chunk_size == FLASH_SECTOR) &&
                flash_content_is(sector_address, data + offset, FLASH_SECTOR)) {
                offset += chunk_size;
                continue;
            }
            if (!sector_is_erased(sector_index)) {
                if (flash_sector_erase(sector_address) != FLASH_OPERATE_DONE) {
                    return false;
                }
                sector_mark_erased(sector_index);
                board_wdt_feed();
            }
        }

        for (size_t done = 0; done < chunk_size; done += sizeof(uint32_t)) {
            uint32_t word;

            memcpy(&word, data + offset + done, sizeof(word));
            if (flash_word_program(chunk_address + done, word) != FLASH_OPERATE_DONE) {
                return false;
            }
        }

        offset += chunk_size;
    }

    return true;
}

int board_flash_write(uint32_t address, uint8_t const *data, size_t size) {
    if ((address < APP_START) || (address >= APP_END) || (size == 0)) {
        return -1;
    }
    if (((address & 3u) != 0) || ((size & 3u) != 0) || (size > (APP_END - address))) {
        return -1;
    }
    if (flash_error) {
        return -1;
    }

    flash_unlock();
    if (!flash_block_write(address, data, size)) {
        flash_error = true;
    }
    flash_lock();

    if (flash_error) {
        return -1;
    }
    if (!flash_content_is(address, data, size)) {
        flash_error = true;
        return -1;
    }
    return 0;
}
