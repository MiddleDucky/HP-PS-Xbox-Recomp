#ifndef HPPS_TRAINER_SHM_H
#define HPPS_TRAINER_SHM_H

#include <stdint.h>

#define HPPS_TRAINER_NAME    "Local\\hpps_trainer"
#define HPPS_TRAINER_MAGIC   0x52545048u
#define HPPS_TRAINER_VERSION 4u

enum { kSpellNone = 0, kSpellFlipendo = 1, kSpellLumos = 2, kSpellDiffindo = 5, kSpellSpongify = 8,
       kSpellIncendio = 10, kSpellAlohomora = 12 };

#define HPPS_PROGRESS_VA   0x3253B0u
#define HPPS_PROGRESS_SIZE 0x4AE4u

#define HPPS_LEVEL_FIRST 6u
#define HPPS_LEVEL_LAST  30u

typedef struct HppsTrainerShm {
    uint32_t magic, version;
    uint32_t pid;
    uint32_t pad1;
    uint64_t mem_offset;

    volatile uint32_t frame;
    volatile uint32_t player;
    volatile float pos[3];
    volatile float health, health_max;
    volatile uint8_t slots[3];
    volatile uint8_t noclip_on;
    volatile uint16_t cards;
    volatile int16_t beans, beans_max;
    volatile uint16_t cards_given;
    volatile uint8_t undo_ready;
    volatile uint8_t pad2;

    volatile uint32_t noclip;
    volatile float fly_speed;
    volatile uint32_t god;
    volatile uint32_t slots_seq;
    volatile uint8_t req_slots[3], pad0;
    volatile uint32_t tp_seq;
    volatile float tp_pos[3];
    volatile uint32_t cards_seq;
    volatile uint32_t bar_seq;
    volatile uint32_t bars_max_seq;
    volatile uint32_t beans_seq;
    volatile uint32_t bag_seq;

    volatile uint32_t cards_given_remove_seq;
    volatile uint32_t cards_all_remove_seq;
    volatile uint32_t bar_remove_seq;
    volatile uint32_t beans_set_seq;
    volatile int16_t beans_value, pad3;
    volatile uint32_t bag_small_seq;
    volatile uint32_t undo_seq;

    volatile uint32_t report_seq, report_done;
    char report_dir[260];

    volatile uint32_t instakill;
    volatile uint32_t level;
    volatile uint32_t warp_seq;
    volatile uint32_t warp_level;
    volatile uint32_t snap_seq, snap_level, snap_now_seq;
    volatile uint8_t snap_block[HPPS_PROGRESS_SIZE];
    volatile uint32_t restore_seq, restore_level;
    volatile uint8_t restore_block[HPPS_PROGRESS_SIZE];
} HppsTrainerShm;

#endif
