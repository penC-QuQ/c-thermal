#include "board_api.h"
#include "boot_flag.h"
#include "at32f435_437.h"
#include <string.h>

#define APP_SECTOR_COUNT (APP_SIZE / FLASH_SECTOR)

static uint8_t erased_sectors[(APP_SECTOR_COUNT + 7u) / 8u];
static bool flash_error;

bool board_flash_has_error(void) {
    return flash_error;
}

void board_flash_init(void) {
    memset(erased_sectors, 0, sizeof(erased_sectors));
    flash_error = false;
}

static bool sector_is_erased(uint32_t index) {
    return (erased_sectors[index >> 3] & (uint8_t)(1u << (index & 7u))) != 0;
}

static void sector_mark_erased(uint32_t index) {
    erased_sectors[index >> 3] |= (uint8_t)(1u << (index & 7u));
}

int board_flash_write(uint32_t address, uint8_t const *data, size_t size) {
    size_t offset = 0;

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
    while (offset < size) {
        uint32_t word_address = address + offset;
        uint32_t sector_address = word_address & ~(FLASH_SECTOR - 1u);
        uint32_t sector_index = (sector_address - APP_START) / FLASH_SECTOR;
        uint32_t word;

        if (!sector_is_erased(sector_index)) {
            if (flash_sector_erase(sector_address) != FLASH_OPERATE_DONE) {
                flash_error = true;
                break;
            }
            sector_mark_erased(sector_index);
        }

        memcpy(&word, data + offset, sizeof(word));
        if (flash_word_program(word_address, word) != FLASH_OPERATE_DONE) {
            flash_error = true;
            break;
        }
        offset += sizeof(word);
    }
    flash_lock();

    if (flash_error) {
        return -1;
    }
    if (memcmp((void const *)address, data, size) != 0) {
        flash_error = true;
        return -1;
    }
    return 0;
}
